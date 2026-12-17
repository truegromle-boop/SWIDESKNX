#pragma once

// Injected by the Makefile from APP_VERSION (e.g. 1.0.1). The fallback keeps
// host-harness builds working without extra defines.
#ifndef DESKNX_VERSION
#define DESKNX_VERSION "1.2.0"
#endif
