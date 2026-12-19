// DeskNX HOME-menu (qlaunch) entry point for the optional NSP package.
//
// This binary is installed as an Atmosphère ExeFS override for program id
// 0100000000001000 (qlaunch) and runs as a single-process SystemApplet. It
// uses only libnx and the shared DeskNX UI; libstratosphere is not required.
//
// The default libnx __appInit opens time:u with six sessions for the whole
// process lifetime. A HOME menu must not do that: it would starve library
// applets and Homebrew of time sessions. This custom init opens only sm,
// appletAE, hid, fs/SD and the default window; time reads go through short
// lived sessions in SwitchPlatform.

#include "app_entry.h"
#include "log.h"
#include "version.h"

#include <switch.h>

namespace {
size_t gGrantedHeapBytes = 0;
} // namespace

size_t desknxHomeHeapBytes() { return gGrantedHeapBytes; }

extern "C" {

// Provided by libnx's display/default_window.c and runtime/newlib.c; declared
// here because the public headers do not expose these runtime hooks.
void __nx_win_init(void);
void __nx_win_exit(void);
void __libnx_init_time(void);

u32 __nx_applet_type = static_cast<u32>(AppletType_SystemApplet);

// The HOME menu shares the applet memory pool with library applets. libnx's
// default heap would claim nearly all free pool memory, leaving nothing for
// the PhotoViewer/hbloader applet that runs Homebrew. Use a bounded ladder and
// keep headroom free in the pool; the UI's own peak is well below 96 MiB.
void __libnx_initheap(void) {
    extern char *fake_heap_start;
    extern char *fake_heap_end;

    constexpr size_t MiB = 1024ull * 1024ull;
    constexpr size_t kLadder[] = {224 * MiB, 192 * MiB, 160 * MiB, 128 * MiB, 112 * MiB, 96 * MiB, 64 * MiB, 48 * MiB,
                                  32 * MiB, 16 * MiB, 8 * MiB};
    constexpr size_t kSafeFloor = 96 * MiB;
    constexpr size_t kHeadroom = 192 * MiB;

    u64 total = 0, used = 0;
    const bool measured = R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) &&
                          R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0));
    const size_t available = (measured && total > used) ? static_cast<size_t>(total - used) : 0;
    const size_t ceiling = available > kHeadroom ? available - kHeadroom : 0;

    void *address = nullptr;
    size_t granted = 0;
    for (size_t requested : kLadder) {
        if (measured && requested > kSafeFloor && requested > ceiling) continue;
        if (R_SUCCEEDED(svcSetHeapSize(&address, requested))) {
            granted = requested;
            break;
        }
    }
    gGrantedHeapBytes = granted;
    if (!granted || !address) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
    fake_heap_start = static_cast<char *>(address);
    fake_heap_end = fake_heap_start + granted;
}

void __appInit(void) {
    Result rc = smInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_SM));

    if (hosversionGet() == 0) {
        rc = setsysInitialize();
        if (R_SUCCEEDED(rc)) {
            SetSysFirmwareVersion fw {};
            if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw)))
                hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
            setsysExit();
        }
    }

    rc = appletInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_AM));

    rc = hidInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_HID));

    // Initialize newlib's wall clock once (needed by libcurl/TLS certificate
    // checks and diagnostics), then release the six time:u sessions right away:
    // a persistent HOME menu must not hold them for the whole session. newlib's
    // time()/gettimeofday() continue from the boot time + tick counter.
    rc = timeInitialize();
    if (R_SUCCEEDED(rc)) {
        __libnx_init_time();
        timeExit();
    }

    rc = fsInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_FS));

    fsdevMountSdmc();
    __nx_win_init();
}

void __appExit(void) {
    __nx_win_exit();
    fsdevUnmountAll();
    fsExit();
    hidExit();
    appletExit();
    smExit();
}

} // extern "C"

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    logInit("DeskNX", DESKNX_VERSION);
    logInstallCrashHandlers();
    LOG_INFO("qlaunch: start version=%s build=%s (HOME menu host)", DESKNX_VERSION, DESKNX_BUILD_ID);
    LOG_INFO("qlaunch: heap granted=%zu MiB", gGrantedHeapBytes / (1024u * 1024u));
    return desknxRunUi();
}
