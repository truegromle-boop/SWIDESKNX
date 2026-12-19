#pragma once

// Injected by the Makefile from APP_VERSION (e.g. 1.0.1). The fallback keeps
// host-harness builds working without extra defines.
#ifndef DESKNX_VERSION
#define DESKNX_VERSION "1.8.10"
#endif

// Short git revision passed by the Makefile / CI. Lets device logs and the
// About/Diagnostics screens distinguish local builds from the published NRO.
#ifndef DESKNX_BUILD_ID
#define DESKNX_BUILD_ID "dev"
#endif
