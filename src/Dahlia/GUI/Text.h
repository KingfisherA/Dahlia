#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/GraphicsTypes.h"
#include "Dahlia/Utilities/Memory.h"

namespace DH {
    class Buffer;
    class BindGroup;
    class BindGroupLayout;
    class CommandList;
    class GraphicsPipeline;
    class Sampler;
    class Texture2D;

    // A font file on disk, or a font in memory (which must outlive any FontManager call using it)
    class DH_API Font {
    public:
        explicit Font(const uint8_t *fontData, size_t fontDataSize)
            : mFontDataPtr(fontData), mFontDataSize(fontDataSize) {
        }

        explicit Font(const std::string_view fontPath): mFontPath(fontPath) {
        }

        Font(const Font &other) = default;
        Font(Font &&) noexcept = delete;

        Font &operator=(const Font &other) = default;

        [[nodiscard]] bool IsMemoryFont() const { return mFontDataPtr != nullptr; }

        [[nodiscard]] const uint8_t* GetFontData() const { return mFontDataPtr; }
        [[nodiscard]] size_t GetMemoryFontSize() const { return mFontDataSize; }
        [[nodiscard]] const std::string& GetFontPath() const { return mFontPath; }

    private:
        const uint8_t *mFontDataPtr = nullptr;
        size_t mFontDataSize = 0;
        std::string mFontPath;
    };

    enum class GlyphRenderingMode : uint8_t {
        // Anti-aliased coverage bitmap (R8 atlas). Only sharp near the size it was rasterised at.
        Bitmap = 0,
        // Multi-channel signed distance field generated with msdfgen (RGBA8 MTSDF atlas: RGB is the
        // MSDF, A the true signed distance). Stays sharp, corners included, at any scale.
        MSDF
    };

    // One glyph of an atlas. Metrics are in em units (1.0 = the font size) in text space, where x
    // points right and y points down, relative to the pen position on the baseline.
    struct DH_API AtlasGlyphInfo {
        glm::vec2 offset{0.0f}; // Top left of the glyph's quad, relative to the pen
        glm::vec2 size{0.0f};   // Size of the quad; zero for glyphs with nothing to draw (spaces)
        glm::vec4 uvRect{0.0f}; // u0, v0 (top left), u1, v1 (bottom right) in the atlas texture
        float advance = 0.0f;   // How far the pen moves after the glyph

        [[nodiscard]] bool IsVisible() const { return size.x > 0.0f && size.y > 0.0f; }
    };

    using FontAtlasMap = std::unordered_map<char32_t, AtlasGlyphInfo>;

    // Line metrics of a font, in em units
    struct DH_API FontMetrics {
        float ascender = 0.0f;   // Top of the tallest glyphs above the baseline (positive)
        float descender = 0.0f;  // Bottom of the lowest glyphs below the baseline (negative)
        float lineHeight = 0.0f; // Baseline to baseline distance
    };

    // Glyphs and metrics shared by the CPU (FontAtlasBitmap) and GPU (FontAtlas) atlases
    class DH_API FontAtlasBase {
    public:
        virtual ~FontAtlasBase() = default;

        [[nodiscard]] const FontAtlasMap &GetAtlasMap() const { return mGlyphs; }
        [[nodiscard]] bool HasGlyph(char32_t c) const { return mGlyphs.contains(c); }
        // The glyph for `c`, or the fallback glyph (U+FFFD, '?' or the first glyph) if the atlas
        // does not have it
        [[nodiscard]] const AtlasGlyphInfo &GetGlyph(char32_t c) const;
        // Kerning adjustment (em) added to the advance of `left` when `right` follows it
        [[nodiscard]] float GetKerning(char32_t left, char32_t right) const;

        [[nodiscard]] const FontMetrics &GetMetrics() const { return mMetrics; }
        [[nodiscard]] GlyphRenderingMode GetRenderingMode() const { return mMode; }
        // MSDF: width in atlas pixels of the distance field around each edge (0 for Bitmap)
        [[nodiscard]] float GetDistanceRange() const { return mDistanceRange; }
        // Pixels per em the glyphs were generated at
        [[nodiscard]] uint32_t GetGlyphResolution() const { return mGlyphResolution; }
        [[nodiscard]] const Dimension2D &GetDimensions() const { return mDimensions; }
        // R8 for Bitmap, RGBA8 for MSDF
        [[nodiscard]] Format GetFormat() const {
            return mMode == GlyphRenderingMode::MSDF ? Format::RGBA8 : Format::R8;
        }

    protected:
        friend class FontManager;

        FontAtlasMap mGlyphs;
        std::unordered_map<uint64_t, float> mKerning; // Key: left << 32 | right
        FontMetrics mMetrics;
        GlyphRenderingMode mMode = GlyphRenderingMode::MSDF;
        float mDistanceRange = 0.0f;
        uint32_t mGlyphResolution = 0;
        Dimension2D mDimensions{0, 0};
        char32_t mFallback = 0;
    };

    // An atlas in CPU memory: tightly packed rows, top row first, in GetFormat()
    class DH_API FontAtlasBitmap : public FontAtlasBase {
    public:
        [[nodiscard]] const uint8_t *GetBitmap() const { return mPixels.data(); }
        [[nodiscard]] const std::vector<uint8_t> &GetPixels() const { return mPixels; }

    private:
        friend class FontManager;
        std::vector<uint8_t> mPixels;
    };

    // An atlas uploaded to a texture, ready for Text
    class DH_API FontAtlas : public FontAtlasBase {
    public:
        explicit FontAtlas(const FontAtlasBitmap &bitmap);

        [[nodiscard]] const sRef<Texture2D> &GetTexture() const { return mTexture; }

    private:
        sRef<Texture2D> mTexture;
    };

    struct DH_API TextLayoutInfo {
        enum class Alignment {
            Left = 0,
            Centre,
            Right,
            // Lines broken by wrapping are stretched to maxWidth; the last line of each paragraph
            // is left aligned
            Justify
        };

        // Top left of the text box in text space (y down)
        glm::vec2 position{0.0f};
        // Em size (font size) in text space units
        float size = 1.0f;
        // Wrap width in text space units; 0 disables wrapping (lines still break at '\n')
        float maxWidth = 0.0f;
        // Multiplier for the font's line height
        float lineSpacing = 1.0f;
        glm::vec4 colour{1.0f};
        // Without a maxWidth lines are aligned within the widest line
        Alignment alignment = Alignment::Left;
    };

    // One visible glyph laid out in text space
    struct DH_API GlyphQuad {
        glm::vec2 position; // Top left
        glm::vec2 size;
        glm::vec4 uvRect;
    };

    class DH_API FontManager {
    public:
        FontManager();
        ~FontManager();
        FontManager(const FontManager &) = delete;
        FontManager &operator=(const FontManager &) = delete;

        constexpr static const char *ASCII_GLYPH_SET =
                " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";

        // glyphResolution: pixels per em the glyphs are generated at. MSDF atlases stay sharp at any
        //                  scale, so 32 to 64 is plenty; Bitmap atlases should match the display size.
        // glyphSet:        UTF-8; '?' and U+FFFD are added for the fallback glyph when the font has them
        // distanceRange:   MSDF only: width in atlas pixels of the distance field around each edge.
        //                  0 picks max(4, glyphResolution / 8).
        // The atlas grows (in powers of two) until every glyph fits, up to the device's maximum
        // texture size.
        sRef<FontAtlasBitmap> CreateFontAtlasBitmap(const Font &font, uint32_t glyphResolution,
                                                    std::string_view glyphSet = ASCII_GLYPH_SET,
                                                    GlyphRenderingMode mode = GlyphRenderingMode::MSDF,
                                                    float distanceRange = 0.0f) const;

        sRef<FontAtlas> CreateFontAtlas(const Font &font, uint32_t glyphResolution,
                                        std::string_view glyphSet = ASCII_GLYPH_SET,
                                        GlyphRenderingMode mode = GlyphRenderingMode::MSDF,
                                        float distanceRange = 0.0f) const;
        static sRef<FontAtlas> CreateFontAtlas(const FontAtlasBitmap &bitmap);

        static const AtlasGlyphInfo &MeasureGlyph(const FontAtlasBase &atlas, char32_t c) {
            return atlas.GetGlyph(c);
        }

        // Lays out UTF-8 text: breaks lines at '\n' and (with maxWidth) between words, applies
        // kerning and alignment, and returns a quad for every visible glyph in text space
        static std::vector<GlyphQuad> LayoutText(std::string_view text,
                                                 const FontAtlasBase &atlas,
                                                 const TextLayoutInfo &layoutInfo = {});
        // Width and height of the laid out text's box, in text space units (the height spans the
        // first line's ascender to the last line's descender)
        static glm::vec2 MeasureText(const FontAtlasBase &atlas, std::string_view text,
                                     const TextLayoutInfo &layoutInfo = {});

    private:
        void* mFontLibrary = nullptr;
    };

    // Draws laid out text as one instanced draw (one instance per glyph). Owns a pipeline built
    // for the render target layout it is created with; draw it inside a render pass on a target
    // with that layout (recreate it if the layout, e.g. the sample count, changes).
    class DH_API Text {
    public:
        explicit Text(const RenderTargetLayout &targetLayout);
        ~Text();

        static sRef<Text> Create(const RenderTargetLayout &targetLayout);

        void AddText(std::string_view text, const TextLayoutInfo &layoutInfo);
        void ClearText();
        // Lays out every string added with the atlas and uploads the glyphs. Call again after
        // AddText/ClearText. The atlas texture is kept alive by the Text.
        void LayoutText(const FontAtlas &atlas);
        // `transform` maps text space to clip space
        void DrawText(CommandList &cmd, const glm::mat4 &transform) const;

        [[nodiscard]] size_t GetGlyphCount() const { return mNoOfGlyphs; }

    private:
        std::vector<std::pair<std::string, TextLayoutInfo> > mTextStrings;

        size_t mNoOfGlyphs = 0;
        uint32_t mQuadVertexCount = 0;
        GlyphRenderingMode mMode = GlyphRenderingMode::MSDF;
        glm::vec2 mUnitRange{0.0f}; // MSDF distance range / atlas size

        sRef<Buffer> mQuadBuffer;
        sRef<Buffer> mGlyphBuffer;
        sRef<Sampler> mAtlasSampler;
        sRef<BindGroupLayout> mAtlasLayout;
        sRef<BindGroup> mAtlasGroup;
        sRef<Texture2D> mAtlasTexture; // The texture mAtlasGroup was created for
        sRef<GraphicsPipeline> mPipeline;
    };
}
