// Tapo Desktop Client – libva loaded at run time
//
// FFmpeg expects libva at link time, but the binary must start on systems without it. These
// functions have libva's names and signatures and forward to the real library once it is
// loaded. Without the library vaGetDisplayDRM() returns NULL and FFmpeg reports that no
// device is available; the player then decodes on the CPU.
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_drmcommon.h>

static void *g_va, *g_drm;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;

static void load(void) {
    g_va = dlopen("libva.so.2", RTLD_NOW | RTLD_LOCAL);
    if (g_va) g_drm = dlopen("libva-drm.so.2", RTLD_NOW | RTLD_LOCAL);
}

static void* sym(int drm, const char* name) {
    pthread_once(&g_once, load);
    void* lib = drm ? g_drm : g_va;
    return lib ? dlsym(lib, name) : NULL;
}

#define FORWARD(ret, fail, drm, name, params, args) \
    ret name params {                               \
        static ret(*volatile fn) params;            \
        if (!fn) fn = (ret(*) params)sym(drm, #name); \
        return fn ? fn args : (fail);               \
    }
#define VA(name, params, args) FORWARD(VAStatus, VA_STATUS_ERROR_UNIMPLEMENTED, 0, name, params, args)

FORWARD(VADisplay, NULL, 1, vaGetDisplayDRM, (int fd), (fd))
FORWARD(const char*, "libva not available", 0, vaErrorStr, (VAStatus s), (s))
FORWARD(const char*, NULL, 0, vaQueryVendorString, (VADisplay d), (d))
FORWARD(int, 0, 0, vaMaxNumProfiles, (VADisplay d), (d))
FORWARD(int, 0, 0, vaMaxNumEntrypoints, (VADisplay d), (d))
FORWARD(int, 0, 0, vaMaxNumImageFormats, (VADisplay d), (d))
FORWARD(VAMessageCallback, NULL, 0, vaSetErrorCallback, (VADisplay d, VAMessageCallback cb, void* u), (d, cb, u))
FORWARD(VAMessageCallback, NULL, 0, vaSetInfoCallback, (VADisplay d, VAMessageCallback cb, void* u), (d, cb, u))

VA(vaInitialize, (VADisplay d, int* major, int* minor), (d, major, minor))
VA(vaTerminate, (VADisplay d), (d))
VA(vaSetDriverName, (VADisplay d, char* n), (d, n))
VA(vaQueryConfigProfiles, (VADisplay d, VAProfile* p, int* n), (d, p, n))
VA(vaQueryConfigEntrypoints, (VADisplay d, VAProfile p, VAEntrypoint* e, int* n), (d, p, e, n))
VA(vaGetConfigAttributes, (VADisplay d, VAProfile p, VAEntrypoint e, VAConfigAttrib* a, int n), (d, p, e, a, n))
VA(vaCreateConfig, (VADisplay d, VAProfile p, VAEntrypoint e, VAConfigAttrib* a, int n, VAConfigID* id), (d, p, e, a, n, id))
VA(vaDestroyConfig, (VADisplay d, VAConfigID id), (d, id))
VA(vaCreateContext, (VADisplay d, VAConfigID c, int w, int h, int flag, VASurfaceID* rt, int n, VAContextID* ctx),
   (d, c, w, h, flag, rt, n, ctx))
VA(vaDestroyContext, (VADisplay d, VAContextID c), (d, c))
VA(vaCreateBuffer, (VADisplay d, VAContextID c, VABufferType t, unsigned int size, unsigned int n, void* data, VABufferID* id),
   (d, c, t, size, n, data, id))
VA(vaDestroyBuffer, (VADisplay d, VABufferID id), (d, id))
VA(vaMapBuffer, (VADisplay d, VABufferID id, void** p), (d, id, p))
VA(vaUnmapBuffer, (VADisplay d, VABufferID id), (d, id))
VA(vaBeginPicture, (VADisplay d, VAContextID c, VASurfaceID s), (d, c, s))
VA(vaRenderPicture, (VADisplay d, VAContextID c, VABufferID* b, int n), (d, c, b, n))
VA(vaEndPicture, (VADisplay d, VAContextID c), (d, c))
VA(vaSyncSurface, (VADisplay d, VASurfaceID s), (d, s))
VA(vaCreateSurfaces, (VADisplay d, unsigned int fmt, unsigned int w, unsigned int h, VASurfaceID* s, unsigned int n,
                      VASurfaceAttrib* a, unsigned int na), (d, fmt, w, h, s, n, a, na))
VA(vaDestroySurfaces, (VADisplay d, VASurfaceID* s, int n), (d, s, n))
VA(vaQuerySurfaceAttributes, (VADisplay d, VAConfigID c, VASurfaceAttrib* a, unsigned int* n), (d, c, a, n))
VA(vaQueryImageFormats, (VADisplay d, VAImageFormat* f, int* n), (d, f, n))
VA(vaCreateImage, (VADisplay d, VAImageFormat* f, int w, int h, VAImage* i), (d, f, w, h, i))
VA(vaDeriveImage, (VADisplay d, VASurfaceID s, VAImage* i), (d, s, i))
VA(vaDestroyImage, (VADisplay d, VAImageID i), (d, i))
VA(vaGetImage, (VADisplay d, VASurfaceID s, int x, int y, unsigned int w, unsigned int h, VAImageID i), (d, s, x, y, w, h, i))
VA(vaPutImage, (VADisplay d, VASurfaceID s, VAImageID i, int sx, int sy, unsigned int sw, unsigned int sh, int dx, int dy,
                unsigned int dw, unsigned int dh), (d, s, i, sx, sy, sw, sh, dx, dy, dw, dh))
VA(vaAcquireBufferHandle, (VADisplay d, VABufferID b, VABufferInfo* i), (d, b, i))
VA(vaReleaseBufferHandle, (VADisplay d, VABufferID b), (d, b))
VA(vaExportSurfaceHandle, (VADisplay d, VASurfaceID s, uint32_t mem, uint32_t flags, void* desc), (d, s, mem, flags, desc))
