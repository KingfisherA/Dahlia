//
// Created by charlie on 27/08/24.
//

#include <algorithm>
#include <atomic>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <thread>

#include "Dahlia/GUI/Text.h"
#include "Dahlia/Graphics/BindGroup.h"
#include "Dahlia/Graphics/Buffer.h"
#include "Dahlia/Graphics/CommandList.h"
#include "Dahlia/Graphics/GraphicsPipeline.h"
#include "Dahlia/Graphics/ShaderModule.h"
#include "Dahlia/Graphics/Texture.h"
#include "Dahlia/Maths/Geometry.h"
#include "Dahlia/Platform/GPUContext.h"
#include "Dahlia/Resources/Resources.h"
#include "Dahlia/Tools/Strings.h"
#include "Dahlia/Utilities/Assert.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <msdfgen.h>
#include <core/ShapeDistanceFinder.h>

namespace DH {
    static const char *GetFreeTypeErrorMsg(FT_Error err) {
#undef FTERRORS_H_
#define FT_ERRORDEF( e, v, s )  case e: return s;
#define FT_ERROR_START_LIST     switch (err) {
#define FT_ERROR_END_LIST       }
#include FT_ERRORS_H
        return "(Unknown error)";
    }

    namespace {
        constexpr char32_t REPLACEMENT_CHARACTER = 0xFFFD;
        // Atlases bigger than this are not created without a GPU context to ask
        constexpr uint32_t DEFAULT_MAX_ATLAS_SIZE = 16384;
        // Kerning pairs are looked up for every pair of glyphs in the set, so only for sets up to
        // this size
        constexpr size_t MAX_KERNED_GLYPHS = 1024;

        uint64_t KerningKey(char32_t left, char32_t right) {
            return ((uint64_t) left << 32) | (uint64_t) right;
        }

        uint32_t NextPowerOfTwo(uint32_t value) {
            uint32_t result = 1;
            while (result < value)
                result <<= 1;
            return result;
        }

        // ---- FreeType outline -> msdfgen shape (as msdfgen-ext's import-font does) ---------------
        struct OutlineContext {
            double scale;
            msdfgen::Point2 position;
            msdfgen::Shape *shape;
            msdfgen::Contour *contour;
        };

        msdfgen::Point2 ToPoint(const FT_Vector *vector, double scale) {
            return {scale * (double) vector->x, scale * (double) vector->y};
        }

        int OutlineMoveTo(const FT_Vector *to, void *user) {
            auto *ctx = static_cast<OutlineContext *>(user);
            if (!(ctx->contour && ctx->contour->edges.empty()))
                ctx->contour = &ctx->shape->addContour();
            ctx->position = ToPoint(to, ctx->scale);
            return 0;
        }

        int OutlineLineTo(const FT_Vector *to, void *user) {
            auto *ctx = static_cast<OutlineContext *>(user);
            const msdfgen::Point2 end = ToPoint(to, ctx->scale);
            if (end != ctx->position) {
                ctx->contour->addEdge(msdfgen::EdgeHolder(ctx->position, end));
                ctx->position = end;
            }
            return 0;
        }

        int OutlineConicTo(const FT_Vector *control, const FT_Vector *to, void *user) {
            auto *ctx = static_cast<OutlineContext *>(user);
            const msdfgen::Point2 end = ToPoint(to, ctx->scale);
            if (end != ctx->position) {
                ctx->contour->addEdge(msdfgen::EdgeHolder(ctx->position, ToPoint(control, ctx->scale), end));
                ctx->position = end;
            }
            return 0;
        }

        int OutlineCubicTo(const FT_Vector *control1, const FT_Vector *control2, const FT_Vector *to, void *user) {
            auto *ctx = static_cast<OutlineContext *>(user);
            const msdfgen::Point2 end = ToPoint(to, ctx->scale);
            const msdfgen::Point2 c1 = ToPoint(control1, ctx->scale), c2 = ToPoint(control2, ctx->scale);
            if (end != ctx->position || msdfgen::crossProduct(c1 - end, c2 - end) != 0.0) {
                ctx->contour->addEdge(msdfgen::EdgeHolder(ctx->position, c1, c2, end));
                ctx->position = end;
            }
            return 0;
        }

        // `scale` converts font units to em
        bool ReadOutline(msdfgen::Shape &shape, FT_Outline *outline, double scale) {
            shape.contours.clear();
            shape.setYAxisOrientation(msdfgen::Y_UPWARD);

            OutlineContext ctx{scale, {}, &shape, nullptr};
            FT_Outline_Funcs funcs{};
            funcs.move_to = &OutlineMoveTo;
            funcs.line_to = &OutlineLineTo;
            funcs.conic_to = &OutlineConicTo;
            funcs.cubic_to = &OutlineCubicTo;
            const FT_Error error = FT_Outline_Decompose(outline, &funcs, &ctx);
            if (!shape.contours.empty() && shape.contours.back().edges.empty())
                shape.contours.pop_back();
            return error == 0;
        }

        // A glyph on its way into the atlas
        struct PendingGlyph {
            char32_t codepoint = 0;
            float advance = 0.0f; // em

            // Pixel box. Bitmap: offset is the FreeType bitmap position (y up); MSDF: the box
            // corner in pixels, from the shape bounds plus half the distance range.
            int width = 0, height = 0;
            int left = 0, top = 0; // Pixels from the pen: left edge, top edge above the baseline
            std::vector<uint8_t> pixels; // width * height * channels, top row first

            msdfgen::Shape shape; // MSDF only
            int boxX = 0, boxY = 0; // MSDF only: bottom left pixel of the box (y up)

            int atlasX = 0, atlasY = 0;
        };

        // Shelf packs the glyphs (tallest first) into a `width` wide atlas with `padding` pixels
        // around each glyph. Returns the height used, or 0 if a glyph is wider than the atlas.
        uint32_t PackGlyphs(std::vector<PendingGlyph> &glyphs, const std::vector<size_t> &order,
                            uint32_t width, int padding) {
            int x = padding, y = padding, shelfHeight = 0;
            for (size_t index: order) {
                PendingGlyph &glyph = glyphs[index];
                if (glyph.width == 0 || glyph.height == 0)
                    continue;
                if (glyph.width + 2 * padding > (int) width)
                    return 0;
                if (x + glyph.width + padding > (int) width) {
                    x = padding;
                    y += shelfHeight + padding;
                    shelfHeight = 0;
                }
                glyph.atlasX = x;
                glyph.atlasY = y;
                x += glyph.width + padding;
                shelfHeight = std::max(shelfHeight, glyph.height);
            }
            return (uint32_t) (y + shelfHeight + padding);
        }

        // Runs fn(i) for i in [0, count) on every hardware thread
        template<typename Fn>
        void ParallelFor(size_t count, Fn &&fn) {
            const size_t threadCount = std::clamp<size_t>(std::thread::hardware_concurrency(), 1, count);
            if (threadCount <= 1) {
                for (size_t i = 0; i < count; i++)
                    fn(i);
                return;
            }

            std::atomic<size_t> next{0};
            std::vector<std::thread> threads;
            threads.reserve(threadCount);
            for (size_t t = 0; t < threadCount; t++)
                threads.emplace_back([&]() {
                    for (size_t i = next++; i < count; i = next++)
                        fn(i);
                });
            for (std::thread &thread: threads)
                thread.join();
        }

        // Loads the glyph outline for MSDF generation. Returns false if the glyph is unusable.
        bool PrepareMSDFGlyph(FT_Face face, FT_UInt glyphIndex, uint32_t resolution, double distanceRange,
                              PendingGlyph &glyph) {
            if (FT_Load_Glyph(face, glyphIndex, FT_LOAD_NO_SCALE))
                return false;

            const double emScale = 1.0 / (face->units_per_EM ? face->units_per_EM : 1);
            glyph.advance = (float) (face->glyph->advance.x * emScale);

            if (face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
                return false;
            if (!ReadOutline(glyph.shape, &face->glyph->outline, emScale))
                return false;
            if (glyph.shape.contours.empty())
                return true; // Nothing to draw (e.g. a space)

            glyph.shape.normalize();
            const msdfgen::Shape::Bounds bounds = glyph.shape.getBounds();

            // TrueType and CFF outlines wind in opposite directions: reverse every contour if a
            // point outside the glyph is "inside"
            const msdfgen::Point2 outerPoint(bounds.l - (bounds.r - bounds.l) - 1.0,
                                             bounds.b - (bounds.t - bounds.b) - 1.0);
            if (msdfgen::SimpleTrueShapeDistanceFinder::oneShotDistance(glyph.shape, outerPoint) > 0.0) {
                for (msdfgen::Contour &contour: glyph.shape.contours)
                    contour.reverse();
            }

            // Corners get different channel colours; 3 radians is msdfgen's recommended threshold
            msdfgen::edgeColoringSimple(glyph.shape, 3.0);

            // Pixel box around the shape, with half the distance range (the furthest a pixel's
            // value can be from 0.5) on every side, plus a pixel for filtering
            const double s = resolution;
            const double pad = 0.5 * distanceRange + 1.0;
            glyph.boxX = (int) std::floor(bounds.l * s - pad);
            glyph.boxY = (int) std::floor(bounds.b * s - pad);
            const int x1 = (int) std::ceil(bounds.r * s + pad);
            const int y1 = (int) std::ceil(bounds.t * s + pad);
            glyph.width = x1 - glyph.boxX;
            glyph.height = y1 - glyph.boxY;
            glyph.left = glyph.boxX;
            glyph.top = y1;
            return true;
        }

        // Generates the glyph's MTSDF into glyph.pixels (RGBA8, top row first). Thread safe.
        void GenerateMSDFGlyph(PendingGlyph &glyph, uint32_t resolution, double distanceRange) {
            if (glyph.width == 0 || glyph.height == 0)
                return;

            const double s = resolution;
            // Shape (em) -> pixels: pixel = s * (point + translate)
            const msdfgen::Projection projection(msdfgen::Vector2(s, s),
                                                 msdfgen::Vector2(-glyph.boxX / s, -glyph.boxY / s));
            // Distances of +-range/2 pixels map to 1 and 0, the edge to 0.5
            const msdfgen::SDFTransformation transformation(
                projection, msdfgen::DistanceMapping(msdfgen::Range(distanceRange / s)));

            msdfgen::Bitmap<float, 4> field(glyph.width, glyph.height); // Row 0 is the bottom
            msdfgen::generateMTSDF(field, glyph.shape, transformation);

            glyph.pixels.resize((size_t) glyph.width * glyph.height * 4);
            for (int row = 0; row < glyph.height; row++) {
                const float *src = field(0, glyph.height - 1 - row);
                uint8_t *dst = glyph.pixels.data() + (size_t) row * glyph.width * 4;
                for (int i = 0; i < glyph.width * 4; i++)
                    dst[i] = msdfgen::pixelFloatToByte(src[i]);
            }
            glyph.shape = {}; // No longer needed
        }

        // Rasterises a coverage bitmap glyph (R8). Returns false if the glyph is unusable.
        bool RenderBitmapGlyph(FT_Face face, FT_UInt glyphIndex, uint32_t resolution, PendingGlyph &glyph) {
            if (FT_Load_Glyph(face, glyphIndex, FT_LOAD_DEFAULT))
                return false;
            if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL))
                return false;

            const FT_GlyphSlot slot = face->glyph;
            const FT_Bitmap &bmp = slot->bitmap;
            glyph.advance = (float) slot->advance.x / 64.0f / (float) resolution;
            glyph.width = (int) bmp.width;
            glyph.height = (int) bmp.rows;
            glyph.left = slot->bitmap_left;
            glyph.top = slot->bitmap_top;

            glyph.pixels.resize((size_t) glyph.width * glyph.height);
            for (int row = 0; row < glyph.height; row++) {
                // A negative pitch means the rows are stored bottom up
                const uint8_t *src = bmp.pitch >= 0
                                         ? bmp.buffer + (size_t) row * bmp.pitch
                                         : bmp.buffer + (size_t) (glyph.height - 1 - row) * (size_t) -bmp.pitch;
                std::copy_n(src, glyph.width, glyph.pixels.data() + (size_t) row * glyph.width);
            }
            return true;
        }
    }

    // ---- FontAtlasBase ---------------------------------------------------------------------------
    const AtlasGlyphInfo &FontAtlasBase::GetGlyph(char32_t c) const {
        if (auto it = mGlyphs.find(c); it != mGlyphs.end())
            return it->second;
        if (auto it = mGlyphs.find(mFallback); it != mGlyphs.end())
            return it->second;

        static const AtlasGlyphInfo EMPTY{};
        return EMPTY;
    }

    float FontAtlasBase::GetKerning(char32_t left, char32_t right) const {
        if (mKerning.empty())
            return 0.0f;
        auto it = mKerning.find(KerningKey(left, right));
        return it != mKerning.end() ? it->second : 0.0f;
    }

    FontAtlas::FontAtlas(const FontAtlasBitmap &bitmap): FontAtlasBase(bitmap) {
        mTexture = Texture2D::Create(bitmap.GetDimensions(), bitmap.GetBitmap(), bitmap.GetFormat());
    }

    // ---- FontManager -----------------------------------------------------------------------------
    FontManager::FontManager() {
        FT_Error error = FT_Init_FreeType((FT_Library*)&mFontLibrary);
        if (error) {
            DH_FATAL(DH::TextString,
                       std::string("FreeType could not create a font library. ")+ GetFreeTypeErrorMsg(error));
            return;
        }
    }

    FontManager::~FontManager() {
        FT_Done_FreeType((FT_Library)mFontLibrary);
    }

    sRef<FontAtlasBitmap> FontManager::CreateFontAtlasBitmap(const Font &font,
                                                             const uint32_t glyphResolution,
                                                             const std::string_view glyphSet,
                                                             const GlyphRenderingMode mode,
                                                             float distanceRange) const {
        if (glyphResolution == 0)
            throw std::invalid_argument("CreateFontAtlas: glyphResolution must be non-zero");

        FT_Face face = nullptr;
        FT_Error error = font.IsMemoryFont()
                             ? FT_New_Memory_Face((FT_Library) mFontLibrary, font.GetFontData(),
                                                  (FT_Long) font.GetMemoryFontSize(), 0, &face)
                             : FT_New_Face((FT_Library) mFontLibrary, font.GetFontPath().c_str(), 0, &face);
        if (error) {
            DH_FATAL(DH::TextString,
                       std::string("FreeType could not create the required font face. ")+ GetFreeTypeErrorMsg(error));
            throw std::runtime_error("FreeType could not create the required font face.");
        }
        // Closes the face however this function exits
        const std::unique_ptr<FT_FaceRec_, FT_Error(*)(FT_Face)> faceOwner(face, &FT_Done_Face);

        const bool msdf = mode == GlyphRenderingMode::MSDF;
        if (msdf && !FT_IS_SCALABLE(face))
            throw std::runtime_error("MSDF font atlases need a scalable (outline) font");
        if (msdf && distanceRange <= 0.0f)
            distanceRange = std::max(4.0f, (float) glyphResolution / 8.0f);
        if (!msdf)
            distanceRange = 0.0f;

        FT_Set_Pixel_Sizes(face, 0, glyphResolution);

        // Code points in the set, without duplicates, plus the fallback glyphs
        std::u32string codepoints = Strings::DecodeUTF8(glyphSet);
        codepoints.push_back(U'?');
        codepoints.push_back(REPLACEMENT_CHARACTER);
        std::sort(codepoints.begin(), codepoints.end());
        codepoints.erase(std::unique(codepoints.begin(), codepoints.end()), codepoints.end());

        // ---- Load every glyph (FreeType faces are single threaded)
        std::vector<PendingGlyph> glyphs;
        glyphs.reserve(codepoints.size());
        std::vector<FT_UInt> glyphIndices;
        size_t skipped = 0;
        for (char32_t codepoint: codepoints) {
            const FT_UInt glyphIndex = FT_Get_Char_Index(face, codepoint);
            if (glyphIndex == 0) {
                // Missing from the font; fallbacks are only added when present
                if (codepoint != U'?' && codepoint != REPLACEMENT_CHARACTER)
                    skipped++;
                continue;
            }

            PendingGlyph glyph;
            glyph.codepoint = codepoint;
            const bool loaded = msdf
                                    ? PrepareMSDFGlyph(face, glyphIndex, glyphResolution, distanceRange, glyph)
                                    : RenderBitmapGlyph(face, glyphIndex, glyphResolution, glyph);
            if (!loaded) {
                skipped++;
                continue;
            }
            glyphs.push_back(std::move(glyph));
            glyphIndices.push_back(glyphIndex);
        }
        if (skipped > 0)
            DH_WARN(DH::FontManager, skipped << " glyph(s) of the glyph set are not in the font and will use the fallback glyph");
        if (glyphs.empty())
            throw std::runtime_error("CreateFontAtlas: the font has none of the glyphs in the glyph set");

        // ---- Generate the distance fields (independent per glyph)
        if (msdf)
            ParallelFor(glyphs.size(), [&](size_t i) {
                GenerateMSDFGlyph(glyphs[i], glyphResolution, distanceRange);
            });

        // ---- Pack: grow a power of two atlas until everything fits
        constexpr int PADDING = 1;
        std::vector<size_t> order(glyphs.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return glyphs[a].height != glyphs[b].height ? glyphs[a].height > glyphs[b].height
                                                        : glyphs[a].width > glyphs[b].width;
        });

        double area = 0.0;
        int widest = 0;
        for (const PendingGlyph &glyph: glyphs) {
            area += (double) (glyph.width + PADDING) * (glyph.height + PADDING);
            widest = std::max(widest, glyph.width);
        }

        const GPUContext *context = GPUContext::Get();
        const uint32_t maxSize = context ? context->GetLimits().maxTextureSize : DEFAULT_MAX_ATLAS_SIZE;
        uint32_t atlasWidth = NextPowerOfTwo(std::max<uint32_t>(
            {64u, (uint32_t) std::ceil(std::sqrt(area)), (uint32_t) (widest + 2 * PADDING)}));
        uint32_t atlasHeight = 0;
        while (true) {
            if (atlasWidth > maxSize)
                throw std::runtime_error("CreateFontAtlas: the glyphs do not fit in the largest texture (" +
                                         std::to_string(maxSize) + "px); use a lower glyphResolution or fewer glyphs");
            const uint32_t used = PackGlyphs(glyphs, order, atlasWidth, PADDING);
            atlasHeight = NextPowerOfTwo(std::max(used, 1u));
            // Keep the atlas no taller than it is wide
            if (used != 0 && atlasHeight <= atlasWidth)
                break;
            atlasWidth *= 2;
        }

        // ---- Build the atlas
        sRef<FontAtlasBitmap> atlas = make<FontAtlasBitmap>();
        const size_t channels = msdf ? 4 : 1;
        // Zero is "far outside" for both bitmaps and distance fields
        atlas->mPixels.assign((size_t) atlasWidth * atlasHeight * channels, 0);
        atlas->mDimensions = {atlasWidth, atlasHeight};
        atlas->mMode = mode;
        atlas->mDistanceRange = distanceRange;
        atlas->mGlyphResolution = glyphResolution;

        const float res = (float) glyphResolution;
        for (const PendingGlyph &glyph: glyphs) {
            AtlasGlyphInfo info;
            info.advance = glyph.advance;

            if (glyph.width > 0 && glyph.height > 0 && !glyph.pixels.empty()) {
                const size_t rowBytes = (size_t) glyph.width * channels;
                for (int row = 0; row < glyph.height; row++)
                    std::copy_n(glyph.pixels.data() + (size_t) row * rowBytes, rowBytes,
                                atlas->mPixels.data() +
                                ((size_t) (glyph.atlasY + row) * atlasWidth + glyph.atlasX) * channels);

                info.offset = {(float) glyph.left / res, -(float) glyph.top / res};
                info.size = {(float) glyph.width / res, (float) glyph.height / res};
                info.uvRect = {
                    (float) glyph.atlasX / (float) atlasWidth,
                    (float) glyph.atlasY / (float) atlasHeight,
                    (float) (glyph.atlasX + glyph.width) / (float) atlasWidth,
                    (float) (glyph.atlasY + glyph.height) / (float) atlasHeight
                };
            }
            atlas->mGlyphs.emplace(glyph.codepoint, info);
        }

        // ---- Fallback, metrics and kerning
        atlas->mFallback = atlas->mGlyphs.contains(REPLACEMENT_CHARACTER) ? REPLACEMENT_CHARACTER
                           : atlas->mGlyphs.contains(U'?')                ? U'?'
                                                                          : glyphs.front().codepoint;

        if (FT_IS_SCALABLE(face)) {
            const float emScale = 1.0f / (float) (face->units_per_EM ? face->units_per_EM : 1);
            atlas->mMetrics = {face->ascender * emScale, face->descender * emScale, face->height * emScale};

            if (FT_HAS_KERNING(face)) {
                if (glyphs.size() <= MAX_KERNED_GLYPHS) {
                    for (size_t l = 0; l < glyphs.size(); l++)
                        for (size_t r = 0; r < glyphs.size(); r++) {
                            FT_Vector kerning{};
                            if (!FT_Get_Kerning(face, glyphIndices[l], glyphIndices[r], FT_KERNING_UNSCALED, &kerning) &&
                                kerning.x != 0)
                                atlas->mKerning.emplace(KerningKey(glyphs[l].codepoint, glyphs[r].codepoint),
                                                        (float) kerning.x * emScale);
                        }
                } else {
                    DH_WARN(DH::FontManager, "Kerning is disabled for glyph sets of more than " << MAX_KERNED_GLYPHS << " glyphs");
                }
            }
        } else {
            const FT_Size_Metrics &metrics = face->size->metrics;
            atlas->mMetrics = {
                (float) (metrics.ascender >> 6) / res, (float) (metrics.descender >> 6) / res,
                (float) (metrics.height >> 6) / res
            };
        }

        return atlas;
    }

    sRef<FontAtlas> FontManager::CreateFontAtlas(const Font &font, const uint32_t glyphResolution,
                                                 const std::string_view glyphSet,
                                                 const GlyphRenderingMode mode,
                                                 const float distanceRange) const {
        return make<FontAtlas>(*CreateFontAtlasBitmap(font, glyphResolution, glyphSet, mode, distanceRange));
    }

    sRef<FontAtlas> FontManager::CreateFontAtlas(const FontAtlasBitmap &bitmap) {
        return make<FontAtlas>(bitmap);
    }

    // ---- Layout ----------------------------------------------------------------------------------
    namespace {
        struct TextLine {
            size_t begin = 0, end = 0; // Code point range, trailing spaces excluded
            float width = 0.0f;
            uint32_t spaces = 0;
            bool wrapped = false; // Ended by wrapping rather than '\n' or the end of the text
        };

        constexpr uint32_t TAB_SPACES = 4;

        bool IsBreakingSpace(char32_t c) {
            return c == U' ' || c == U'\t' || c == 0x3000; // Not U+00A0 (no-break space)
        }

        float Advance(const FontAtlasBase &atlas, char32_t c) {
            if (c == U'\t')
                return atlas.GetGlyph(U' ').advance * TAB_SPACES;
            return atlas.GetGlyph(c).advance;
        }

        // Pen advance (text space units) across [begin, end), with kerning
        float RunWidth(const std::u32string &text, size_t begin, size_t end, const FontAtlasBase &atlas, float size) {
            float width = 0.0f;
            for (size_t i = begin; i < end; i++) {
                if (i > begin)
                    width += atlas.GetKerning(text[i - 1], text[i]) * size;
                width += Advance(atlas, text[i]) * size;
            }
            return width;
        }

        TextLine MakeLine(const std::u32string &text, size_t begin, size_t end, bool wrapped,
                          const FontAtlasBase &atlas, float size) {
            while (end > begin && IsBreakingSpace(text[end - 1]))
                end--;
            TextLine line{begin, end, RunWidth(text, begin, end, atlas, size), 0, wrapped};
            for (size_t i = begin; i < end; i++)
                line.spaces += IsBreakingSpace(text[i]) ? 1 : 0;
            return line;
        }

        // Splits text into lines at '\n' and, with a maxWidth, greedily between words (words wider
        // than the line are broken between glyphs)
        std::vector<TextLine> BreakLines(const std::u32string &text, const FontAtlasBase &atlas,
                                         const TextLayoutInfo &info) {
            std::vector<TextLine> lines;
            const float size = info.size;
            const float maxWidth = info.maxWidth;

            size_t paragraphStart = 0;
            while (true) {
                size_t paragraphEnd = text.find(U'\n', paragraphStart);
                if (paragraphEnd == std::u32string::npos)
                    paragraphEnd = text.size();

                size_t lineStart = paragraphStart;
                while (true) {
                    float pen = 0.0f;
                    size_t lastBreak = std::u32string::npos;
                    size_t next = std::u32string::npos; // Start of the next line if this one wraps
                    size_t lineEnd = paragraphEnd;

                    for (size_t i = lineStart; i < paragraphEnd; i++) {
                        const char32_t c = text[i];
                        const float kerning = i > lineStart ? atlas.GetKerning(text[i - 1], c) * size : 0.0f;
                        const float advance = Advance(atlas, c) * size;

                        if (IsBreakingSpace(c)) {
                            // Break opportunity: only once the line has something before it
                            if (i > lineStart && !IsBreakingSpace(text[i - 1]))
                                lastBreak = i;
                        } else if (maxWidth > 0.0f && i > lineStart && pen + kerning + advance > maxWidth) {
                            if (lastBreak != std::u32string::npos) {
                                lineEnd = lastBreak;
                                next = lastBreak;
                                while (next < paragraphEnd && IsBreakingSpace(text[next]))
                                    next++;
                            } else {
                                lineEnd = i; // The word is wider than the line
                                next = i;
                            }
                            break;
                        }
                        pen += kerning + advance;
                    }

                    if (next == std::u32string::npos) {
                        lines.push_back(MakeLine(text, lineStart, paragraphEnd, false, atlas, size));
                        break;
                    }
                    lines.push_back(MakeLine(text, lineStart, lineEnd, true, atlas, size));
                    lineStart = next;
                    if (lineStart >= paragraphEnd) {
                        // Only spaces were left after the break
                        lines.back().wrapped = false;
                        break;
                    }
                }

                if (paragraphEnd >= text.size())
                    break;
                paragraphStart = paragraphEnd + 1;
            }
            return lines;
        }

        float LineAdvance(const FontAtlasBase &atlas, const TextLayoutInfo &info) {
            return atlas.GetMetrics().lineHeight * info.size * info.lineSpacing;
        }
    }

    std::vector<GlyphQuad> FontManager::LayoutText(const std::string_view utf8, const FontAtlasBase &atlas,
                                                   const TextLayoutInfo &info) {
        const std::u32string text = Strings::DecodeUTF8(utf8);
        const std::vector<TextLine> lines = BreakLines(text, atlas, info);
        const float size = info.size;

        float boxWidth = info.maxWidth;
        if (boxWidth <= 0.0f)
            for (const TextLine &line: lines)
                boxWidth = std::max(boxWidth, line.width);

        std::vector<GlyphQuad> quads;
        quads.reserve(text.size());

        const float lineAdvance = LineAdvance(atlas, info);
        float baseline = info.position.y + atlas.GetMetrics().ascender * size;
        for (const TextLine &line: lines) {
            const float slack = std::max(boxWidth - line.width, 0.0f);
            float pen = info.position.x;
            float spaceStretch = 0.0f;
            switch (info.alignment) {
                case TextLayoutInfo::Alignment::Left:
                    break;
                case TextLayoutInfo::Alignment::Centre:
                    pen += 0.5f * slack;
                    break;
                case TextLayoutInfo::Alignment::Right:
                    pen += slack;
                    break;
                case TextLayoutInfo::Alignment::Justify:
                    if (line.wrapped && line.spaces > 0 && info.maxWidth > 0.0f)
                        spaceStretch = slack / (float) line.spaces;
                    break;
            }

            for (size_t i = line.begin; i < line.end; i++) {
                const char32_t c = text[i];
                if (i > line.begin)
                    pen += atlas.GetKerning(text[i - 1], c) * size;

                const AtlasGlyphInfo &glyph = atlas.GetGlyph(c);
                if (glyph.IsVisible() && !IsBreakingSpace(c))
                    quads.push_back({
                        {pen + glyph.offset.x * size, baseline + glyph.offset.y * size},
                        glyph.size * size,
                        glyph.uvRect
                    });

                pen += Advance(atlas, c) * size;
                if (IsBreakingSpace(c))
                    pen += spaceStretch;
            }
            baseline += lineAdvance;
        }
        return quads;
    }

    glm::vec2 FontManager::MeasureText(const FontAtlasBase &atlas, const std::string_view utf8,
                                       const TextLayoutInfo &info) {
        const std::vector<TextLine> lines = BreakLines(Strings::DecodeUTF8(utf8), atlas, info);
        float width = 0.0f;
        for (const TextLine &line: lines)
            width = std::max(width, line.width);

        const FontMetrics &metrics = atlas.GetMetrics();
        const float height = (metrics.ascender - metrics.descender) * info.size +
                             (float) (lines.size() - 1) * LineAdvance(atlas, info);
        return {width, height};
    }

    // ---- Text ------------------------------------------------------------------------------------
    namespace {
        struct TextPushConstants {
            glm::mat4 transform;
            // xy: MSDF distance range / atlas size, z: 1 for MSDF, 0 for Bitmap
            glm::vec4 params;
        };
        static_assert(sizeof(TextPushConstants) <= MAX_PUSH_CONSTANT_SIZE);

        // Per instance glyph data: vec4 rect (position.xy, size.zw), vec4 uv rect, vec4 colour
        constexpr uint32_t GLYPH_FLOATS = 12;
        constexpr uint32_t QUAD_BINDING = 0;
        constexpr uint32_t GLYPH_BINDING = 1;
    }

    Text::Text(const RenderTargetLayout &targetLayout) {
        const Mesh_F32 quad = Mesh_F32::RemoveIndexing(Geometry::CreateQuad());
        mQuadVertexCount = (uint32_t) (quad.GetVertexFloatCount() / quad.GetVertexSize());
        mQuadBuffer = Buffer::Create({quad.GetVertexFloatCount() * sizeof(float), BufferUsage::Vertex},
                                     quad.GetVertexArray().data());

        mAtlasSampler = Sampler::Create({Filter::Linear, Filter::Linear});
        mAtlasLayout = BindGroupLayout::Create({
            {0, ShaderResourceType::CombinedTextureSampler, ShaderStage::Fragment}
        });

        GraphicsPipelineDesc desc;
        desc.vertexShader = ShaderModule::Create(ShaderStage::Vertex, Res::ShaderSources::GetTextVert());
        desc.fragmentShader = ShaderModule::Create(ShaderStage::Fragment, Res::ShaderSources::GetTextFrag());
        desc.vertexBindings = {
            {QUAD_BINDING, quad.GetVertexSize() * (uint32_t) sizeof(float), false},
            {GLYPH_BINDING, GLYPH_FLOATS * sizeof(float), true},
        };
        desc.vertexAttributes = {
            {0, QUAD_BINDING, Format::RG32F, 0},
            {1, GLYPH_BINDING, Format::RGBA32F, 0},
            {2, GLYPH_BINDING, Format::RGBA32F, 4 * sizeof(float)},
            {3, GLYPH_BINDING, Format::RGBA32F, 8 * sizeof(float)},
        };
        desc.depth.testEnabled = false;
        desc.depth.writeEnabled = false;
        desc.blend = BlendPreset::Alpha;
        desc.targetLayout = targetLayout;
        desc.bindGroupLayouts = {mAtlasLayout};
        desc.pushConstantSize = sizeof(TextPushConstants);

        mPipeline = GraphicsPipeline::Create(desc);
    }

    Text::~Text() = default;

    sRef<Text> Text::Create(const RenderTargetLayout &targetLayout) {
        return make<Text>(targetLayout);
    }

    void Text::AddText(const std::string_view text, const TextLayoutInfo &layoutInfo) {
        mTextStrings.emplace_back(text, layoutInfo);
    }

    void Text::ClearText() {
        mTextStrings.clear();
    }

    void Text::LayoutText(const FontAtlas &atlas) {
        std::vector<float> packed;
        for (const auto &[text, info]: mTextStrings) {
            for (const GlyphQuad &quad: FontManager::LayoutText(text, atlas, info)) {
                packed.insert(packed.end(), {
                                  quad.position.x, quad.position.y, quad.size.x, quad.size.y,
                                  quad.uvRect.x, quad.uvRect.y, quad.uvRect.z, quad.uvRect.w,
                                  info.colour.r, info.colour.g, info.colour.b, info.colour.a
                              });
            }
        }

        mNoOfGlyphs = packed.size() / GLYPH_FLOATS;

        const size_t byteSize = packed.size() * sizeof(float);
        if (byteSize > 0) {
            if (!mGlyphBuffer)
                mGlyphBuffer = Buffer::Create({byteSize, BufferUsage::Vertex, BufferMemory::Dynamic}, packed.data());
            else if (mGlyphBuffer->GetSize() < byteSize)
                mGlyphBuffer->Resize(byteSize, packed.data());
            else
                mGlyphBuffer->Update(packed.data(), byteSize);
        }

        mMode = atlas.GetRenderingMode();
        const Dimension2D &dims = atlas.GetDimensions();
        mUnitRange = {atlas.GetDistanceRange() / (float) dims.x, atlas.GetDistanceRange() / (float) dims.y};

        if (mAtlasTexture != atlas.GetTexture()) {
            mAtlasTexture = atlas.GetTexture();
            mAtlasGroup = BindGroup::Create(mAtlasLayout, {
                                                BindGroupEntry::TextureSampler(0, mAtlasTexture, mAtlasSampler)
                                            });
        }
    }

    void Text::DrawText(CommandList &cmd, const glm::mat4 &transform) const {
        if (mNoOfGlyphs == 0 || !mAtlasGroup)
            return;

        cmd.BindPipeline(*mPipeline);
        cmd.BindVertexBuffer(QUAD_BINDING, *mQuadBuffer);
        cmd.BindVertexBuffer(GLYPH_BINDING, *mGlyphBuffer);
        cmd.BindGroup(0, *mAtlasGroup);
        cmd.PushConstants(TextPushConstants{
            transform, {mUnitRange, mMode == GlyphRenderingMode::MSDF ? 1.0f : 0.0f, 0.0f}
        });

        cmd.Draw(mQuadVertexCount, (uint32_t) mNoOfGlyphs);
    }
} // DH
