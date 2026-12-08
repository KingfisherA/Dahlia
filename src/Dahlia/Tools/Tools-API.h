#pragma once

// Export macro for DahliaTools. DahliaTools is a static library, linked into Dahlia and into
// applications directly, so nothing is imported or exported. (Using DH_API here would make
// applications look for these functions in Dahlia.dll.) If DahliaTools ever becomes a shared
// library, define this like DH_API in Dahlia-API.h.
#define DH_TOOLS_API
