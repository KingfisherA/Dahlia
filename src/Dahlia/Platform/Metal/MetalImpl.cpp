//MetalImpl.cpp
#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif
#define NS_PRIVATE_IMPLEMENTATION
#define CA_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>
