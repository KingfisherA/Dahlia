#pragma once

// DH_API exports a declaration from Dahlia.dll (DH_BUILD is defined only while building Dahlia) and
// imports it everywhere else. It is empty on other platforms and when DH_STATIC is defined.
//
// Use it on:
//  - classes with member functions or static data defined in a .cpp (class DH_API Foo)
//  - base classes of exported classes
//  - free functions defined in a .cpp (DH_API void Foo();)
// Do not use it on enums, templates, inline free functions, or classes that are entirely
// header-only. Applications would then import functions Dahlia.dll never exports. DahliaTools
// (a static library) uses DH_TOOLS_API instead.
#ifdef _WIN32

#ifdef DH_STATIC
#define DH_API
#else
#ifdef DH_BUILD
#define DH_API __declspec(dllexport)
#else
#define DH_API __declspec(dllimport)
#endif
#endif

#else
#define DH_API
#endif