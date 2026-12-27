/* vkcore.c - infraestrutura Vulkan do port (etapa 1). Ver vkcore.h. */
#define _GNU_SOURCE
#include "vkcore.h"

#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void vkc_logf(VkcCtx *c, const char *fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (c && c->log)
        c->log(c->log_user, b);
}

static VKAPI_ATTR VkBool32 VKAPI_CALL dbg_cb(VkDebugUtilsMessageSeverityFlagBitsEXT sev, VkDebugUtilsMessageTypeFlagsEXT type,
                                             const VkDebugUtilsMessengerCallbackDataEXT *d, void *u) {
    (void)type;
    VkcCtx *c = (VkcCtx *)u;
    if (sev & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)) {
        c->validation_msgs++;
        if (c->validation_msgs <= 8)
            vkc_logf(c, "VALIDACAO: %s", d->pMessage);
    }
    return VK_FALSE;
}

/* ------------------------------------------------------------------ contexto */
static VkcOpener s_opener;
static void *s_opener_user;

void vkc_set_opener(VkcOpener fn, void *user) {
    s_opener = fn;
    s_opener_user = user;
}

VkcCtx *vkc_create(const char *libname, int validate, int want_surface_ext, VkcLog log, void *user) {
    VkcCtx *c = (VkcCtx *)calloc(1, sizeof *c);
    if (!c)
        return NULL;
    c->log = log;
    c->log_user = user;
    if (s_opener) {
        c->lib = s_opener(s_opener_user, libname);
        if (c->lib)
            c->custom_driver = 1;
        else
            vkc_logf(c, "AVISO: o driver personalizado nao abriu; usando a libvulkan do sistema");
    }
    if (!c->lib)
        c->lib = dlopen(libname ? libname : "libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!c->lib)
        c->lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!c->lib) {
        vkc_logf(c, "ERRO: nao abriu a libvulkan (%s)", dlerror());
        free(c);
        return NULL;
    }
    c->gipa = (PFN_vkGetInstanceProcAddr)dlsym(c->lib, "vkGetInstanceProcAddr");
    if (!c->gipa) {
        vkc_logf(c, "ERRO: vkGetInstanceProcAddr ausente");
        free(c);
        return NULL;
    }
#define X(n) c->f.n = (PFN_##n)c->gipa(NULL, #n);
    VKC_GLOBAL_FUNCS(X)
#undef X
    if (!c->f.vkCreateInstance) {
        vkc_logf(c, "ERRO: vkCreateInstance ausente");
        free(c);
        return NULL;
    }

    const char *layers[1];
    uint32_t nl = 0;
    if (validate && c->f.vkEnumerateInstanceLayerProperties) {
        uint32_t n = 0;
        c->f.vkEnumerateInstanceLayerProperties(&n, NULL);
        VkLayerProperties *lp = (VkLayerProperties *)calloc(n ? n : 1, sizeof *lp);
        if (lp && n) {
            c->f.vkEnumerateInstanceLayerProperties(&n, lp);
            for (uint32_t i = 0; i < n; i++)
                if (!strcmp(lp[i].layerName, "VK_LAYER_KHRONOS_validation"))
                    layers[nl++] = "VK_LAYER_KHRONOS_validation";
        }
        free(lp);
    }
    uint32_t ne = 0, nav = 0;
    c->f.vkEnumerateInstanceExtensionProperties(NULL, &nav, NULL);
    VkExtensionProperties *ep = (VkExtensionProperties *)calloc(nav ? nav : 1, sizeof *ep);
    if (nav)
        c->f.vkEnumerateInstanceExtensionProperties(NULL, &nav, ep);
    const char *exts[4];
#define HAS(name) ({ int h_ = 0; for (uint32_t i_ = 0; i_ < nav; i_++) if (!strcmp(ep[i_].extensionName, name)) h_ = 1; h_; })
    if (want_surface_ext) {
        if (HAS("VK_KHR_surface"))
            exts[ne++] = "VK_KHR_surface";
#ifdef VKC_ANDROID
        if (HAS("VK_KHR_android_surface"))
            exts[ne++] = "VK_KHR_android_surface";
#else
        if (HAS("VK_EXT_headless_surface"))
            exts[ne++] = "VK_EXT_headless_surface";
#endif
    }
    int dbg = nl > 0 && HAS("VK_EXT_debug_utils");
    if (dbg)
        exts[ne++] = "VK_EXT_debug_utils";
#undef HAS
    free(ep);

    VkApplicationInfo app;
    memset(&app, 0, sizeof app);
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "dbziw";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ic;
    memset(&ic, 0, sizeof ic);
    ic.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ic.pApplicationInfo = &app;
    ic.enabledLayerCount = nl;
    ic.ppEnabledLayerNames = layers;
    ic.enabledExtensionCount = ne;
    ic.ppEnabledExtensionNames = exts;
    VkResult r = c->f.vkCreateInstance(&ic, NULL, &c->inst);
    if (r != VK_SUCCESS) {
        vkc_logf(c, "ERRO: vkCreateInstance falhou (%d)", (int)r);
        free(c);
        return NULL;
    }
#define X(n) c->f.n = (PFN_##n)c->gipa(c->inst, #n);
    VKC_INSTANCE_FUNCS(X)
#undef X
    c->validation_on = nl > 0;
    if (dbg && c->f.vkCreateDebugUtilsMessengerEXT) {
        VkDebugUtilsMessengerCreateInfoEXT mi;
        memset(&mi, 0, sizeof mi);
        mi.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = dbg_cb;
        mi.pUserData = c;
        c->f.vkCreateDebugUtilsMessengerEXT(c->inst, &mi, NULL, &c->msgr);
    }
    return c;
}

int vkc_surface_headless(VkcCtx *c) {
    if (!c->f.vkCreateHeadlessSurfaceEXT)
        return -1;
    VkHeadlessSurfaceCreateInfoEXT si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT;
    return c->f.vkCreateHeadlessSurfaceEXT(c->inst, &si, NULL, &c->surface) == VK_SUCCESS ? 0 : -1;
}

#ifdef VKC_ANDROID
int vkc_surface_android(VkcCtx *c, void *win) {
    PFN_vkCreateAndroidSurfaceKHR fn = (PFN_vkCreateAndroidSurfaceKHR)c->gipa(c->inst, "vkCreateAndroidSurfaceKHR");
    if (!fn)
        return -1;
    VkAndroidSurfaceCreateInfoKHR si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    si.window = (struct ANativeWindow *)win;
    return fn(c->inst, &si, NULL, &c->surface) == VK_SUCCESS ? 0 : -1;
}
#endif

int vkc_pick_device(VkcCtx *c, int need_swapchain) {
    uint32_t n = 0;
    c->f.vkEnumeratePhysicalDevices(c->inst, &n, NULL);
    if (!n) {
        vkc_logf(c, "ERRO: nenhum dispositivo Vulkan");
        return -1;
    }
    if (n > 8)
        n = 8;
    VkPhysicalDevice pds[8];
    c->f.vkEnumeratePhysicalDevices(c->inst, &n, pds);
    for (uint32_t d = 0; d < n; d++) {
        uint32_t nq = 0;
        c->f.vkGetPhysicalDeviceQueueFamilyProperties(pds[d], &nq, NULL);
        if (nq > 16)
            nq = 16;
        VkQueueFamilyProperties q[16];
        c->f.vkGetPhysicalDeviceQueueFamilyProperties(pds[d], &nq, q);
        for (uint32_t i = 0; i < nq; i++) {
            if (!(q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
                continue;
            if (need_swapchain && c->surface) {
                VkBool32 ok = VK_FALSE;
                c->f.vkGetPhysicalDeviceSurfaceSupportKHR(pds[d], i, c->surface, &ok);
                if (!ok)
                    continue;
            }
            c->pd = pds[d];
            c->qfam = i;
            c->f.vkGetPhysicalDeviceProperties(c->pd, &c->props);
            c->f.vkGetPhysicalDeviceFeatures(c->pd, &c->feats);
            c->f.vkGetPhysicalDeviceMemoryProperties(c->pd, &c->mem);
            return 0;
        }
    }
    vkc_logf(c, "ERRO: nenhum dispositivo com fila grafica%s", need_swapchain ? " e apresentacao" : "");
    return -1;
}

int vkc_make_device(VkcCtx *c, int need_swapchain) {
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qi;
    memset(&qi, 0, sizeof qi);
    qi.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qi.queueFamilyIndex = c->qfam;
    qi.queueCount = 1;
    qi.pQueuePriorities = &prio;
    VkPhysicalDeviceFeatures en;
    memset(&en, 0, sizeof en);
    en.dualSrcBlend = c->feats.dualSrcBlend;
    en.independentBlend = c->feats.independentBlend;
    en.samplerAnisotropy = c->feats.samplerAnisotropy;
    const char *exts[2];
    uint32_t ne = 0;
    if (need_swapchain) {
        uint32_t n = 0;
        c->f.vkEnumerateDeviceExtensionProperties(c->pd, NULL, &n, NULL);
        VkExtensionProperties *ep = (VkExtensionProperties *)calloc(n ? n : 1, sizeof *ep);
        if (n)
            c->f.vkEnumerateDeviceExtensionProperties(c->pd, NULL, &n, ep);
        for (uint32_t i = 0; i < n; i++)
            if (!strcmp(ep[i].extensionName, "VK_KHR_swapchain"))
                c->has_swapchain_ext = 1;
        free(ep);
        if (!c->has_swapchain_ext) {
            vkc_logf(c, "ERRO: VK_KHR_swapchain ausente");
            return -1;
        }
        exts[ne++] = "VK_KHR_swapchain";
    }
    VkDeviceCreateInfo di;
    memset(&di, 0, sizeof di);
    di.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.pEnabledFeatures = &en;
    di.enabledExtensionCount = ne;
    di.ppEnabledExtensionNames = exts;
    VkResult r = c->f.vkCreateDevice(c->pd, &di, NULL, &c->dev);
    if (r != VK_SUCCESS) {
        vkc_logf(c, "ERRO: vkCreateDevice falhou (%d)", (int)r);
        return -1;
    }
#define X(n) c->f.n = (PFN_##n)c->f.vkGetDeviceProcAddr(c->dev, #n);
    VKC_DEVICE_FUNCS(X)
#undef X
    c->f.vkGetDeviceQueue(c->dev, c->qfam, 0, &c->queue);
    VkCommandPoolCreateInfo pi;
    memset(&pi, 0, sizeof pi);
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pi.queueFamilyIndex = c->qfam;
    if (c->f.vkCreateCommandPool(c->dev, &pi, NULL, &c->pool) != VK_SUCCESS) {
        vkc_logf(c, "ERRO: vkCreateCommandPool falhou");
        return -1;
    }
    return 0;
}

void vkc_destroy(VkcCtx *c) {
    if (!c)
        return;
    if (c->dev) {
        c->f.vkDeviceWaitIdle(c->dev);
        for (int i = 0; i < 2; i++)
            if (c->samp[i])
                c->f.vkDestroySampler(c->dev, c->samp[i], NULL);
        if (c->pool)
            c->f.vkDestroyCommandPool(c->dev, c->pool, NULL);
        c->f.vkDestroyDevice(c->dev, NULL);
    }
    if (c->surface && c->f.vkDestroySurfaceKHR)
        c->f.vkDestroySurfaceKHR(c->inst, c->surface, NULL);
    if (c->msgr && c->f.vkDestroyDebugUtilsMessengerEXT)
        c->f.vkDestroyDebugUtilsMessengerEXT(c->inst, c->msgr, NULL);
    if (c->inst)
        c->f.vkDestroyInstance(c->inst, NULL);
    free(c);
}

/* ------------------------------------------------------------------ memoria, imagens, buffers */
static int find_mem(VkcCtx *c, uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags fallback) {
    for (int pass = 0; pass < 2; pass++) {
        VkMemoryPropertyFlags w = pass == 0 ? want : fallback;
        for (uint32_t i = 0; i < c->mem.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (c->mem.memoryTypes[i].propertyFlags & w) == w)
                return (int)i;
    }
    return -1;
}

static VkImageAspectFlags aspect_of(VkFormat f) {
    if (f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_X8_D24_UNORM_PACK32)
        return VK_IMAGE_ASPECT_DEPTH_BIT;
    if (f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT || f == VK_FORMAT_D16_UNORM_S8_UINT)
        return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    return VK_IMAGE_ASPECT_COLOR_BIT;
}

int vkc_image_create(VkcCtx *c, VkcImage *im, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    memset(im, 0, sizeof *im);
    im->fmt = fmt;
    im->w = w;
    im->h = h;
    im->aspect = aspect ? aspect : aspect_of(fmt);
    im->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageCreateInfo ci;
    memset(&ci, 0, sizeof ci);
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent.width = w;
    ci.extent.height = h;
    ci.extent.depth = 1;
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (c->f.vkCreateImage(c->dev, &ci, NULL, &im->img) != VK_SUCCESS)
        return -1;
    VkMemoryRequirements mr;
    c->f.vkGetImageMemoryRequirements(c->dev, im->img, &mr);
    int mt = find_mem(c, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
    if (mt < 0)
        return -1;
    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = (uint32_t)mt;
    if (c->f.vkAllocateMemory(c->dev, &ai, NULL, &im->mem) != VK_SUCCESS)
        return -1;
    c->f.vkBindImageMemory(c->dev, im->img, im->mem, 0);
    VkImageViewCreateInfo vi;
    memset(&vi, 0, sizeof vi);
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = im->img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange.aspectMask = im->aspect;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    if (c->f.vkCreateImageView(c->dev, &vi, NULL, &im->view) != VK_SUCCESS)
        return -1;
    return 0;
}

void vkc_image_destroy(VkcCtx *c, VkcImage *im) {
    if (im->view)
        c->f.vkDestroyImageView(c->dev, im->view, NULL);
    if (im->img)
        c->f.vkDestroyImage(c->dev, im->img, NULL);
    if (im->mem)
        c->f.vkFreeMemory(c->dev, im->mem, NULL);
    memset(im, 0, sizeof *im);
}

int vkc_buffer_create(VkcCtx *c, VkcBuffer *b, VkDeviceSize size, VkBufferUsageFlags usage, int host_visible) {
    memset(b, 0, sizeof *b);
    b->size = size;
    VkBufferCreateInfo ci;
    memset(&ci, 0, sizeof ci);
    ci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ci.size = size;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (c->f.vkCreateBuffer(c->dev, &ci, NULL, &b->buf) != VK_SUCCESS)
        return -1;
    VkMemoryRequirements mr;
    c->f.vkGetBufferMemoryRequirements(c->dev, b->buf, &mr);
    VkMemoryPropertyFlags want = host_visible ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
                                              : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    int mt = find_mem(c, mr.memoryTypeBits, want, host_visible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT : 0);
    if (mt < 0)
        return -1;
    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = (uint32_t)mt;
    if (c->f.vkAllocateMemory(c->dev, &ai, NULL, &b->mem) != VK_SUCCESS)
        return -1;
    c->f.vkBindBufferMemory(c->dev, b->buf, b->mem, 0);
    if (host_visible && c->f.vkMapMemory(c->dev, b->mem, 0, VK_WHOLE_SIZE, 0, &b->map) != VK_SUCCESS)
        return -1;
    return 0;
}

void vkc_buffer_destroy(VkcCtx *c, VkcBuffer *b) {
    if (b->map)
        c->f.vkUnmapMemory(c->dev, b->mem);
    if (b->buf)
        c->f.vkDestroyBuffer(c->dev, b->buf, NULL);
    if (b->mem)
        c->f.vkFreeMemory(c->dev, b->mem, NULL);
    memset(b, 0, sizeof *b);
}

VkSampler vkc_sampler(VkcCtx *c, VkFilter filter) {
    int i = filter == VK_FILTER_LINEAR ? 1 : 0;
    if (c->samp[i])
        return c->samp[i];
    VkSamplerCreateInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = filter;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    c->f.vkCreateSampler(c->dev, &si, NULL, &c->samp[i]);
    return c->samp[i];
}

/* ------------------------------------------------------------------ comandos */
VkCommandBuffer vkc_cmd_begin(VkcCtx *c) {
    VkCommandBufferAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = c->pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    if (c->f.vkAllocateCommandBuffers(c->dev, &ai, &cb) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    VkCommandBufferBeginInfo bi;
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    c->f.vkBeginCommandBuffer(cb, &bi);
    return cb;
}

int vkc_cmd_end_submit(VkcCtx *c, VkCommandBuffer cb) {
    c->f.vkEndCommandBuffer(cb);
    VkFenceCreateInfo fi;
    memset(&fi, 0, sizeof fi);
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    c->f.vkCreateFence(c->dev, &fi, NULL, &fence);
    VkSubmitInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    int rc = c->f.vkQueueSubmit(c->queue, 1, &si, fence) == VK_SUCCESS ? 0 : -1;
    if (rc == 0)
        c->f.vkWaitForFences(c->dev, 1, &fence, VK_TRUE, 10000000000ull);
    c->f.vkDestroyFence(c->dev, fence, NULL);
    c->f.vkFreeCommandBuffers(c->dev, c->pool, 1, &cb);
    return rc;
}

static void layout_masks(VkImageLayout l, VkAccessFlags *acc, VkPipelineStageFlags *st) {
    switch (l) {
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        *acc = VK_ACCESS_TRANSFER_WRITE_BIT;
        *st = VK_PIPELINE_STAGE_TRANSFER_BIT;
        break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        *acc = VK_ACCESS_TRANSFER_READ_BIT;
        *st = VK_PIPELINE_STAGE_TRANSFER_BIT;
        break;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        *acc = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        *st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        break;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
        *acc = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *st = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        *acc = VK_ACCESS_SHADER_READ_BIT;
        *st = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        break;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
        *acc = 0;
        *st = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        break;
    default:
        *acc = 0;
        *st = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        break;
    }
}

void vkc_transition(VkcCtx *c, VkCommandBuffer cb, VkcImage *im, VkImageLayout to) {
    if (im->layout == to)
        return;
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof b);
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    VkPipelineStageFlags ss, ds;
    layout_masks(im->layout, &b.srcAccessMask, &ss);
    layout_masks(to, &b.dstAccessMask, &ds);
    b.oldLayout = im->layout;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im->img;
    b.subresourceRange.aspectMask = im->aspect;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    c->f.vkCmdPipelineBarrier(cb, ss, ds, 0, 0, NULL, 0, NULL, 1, &b);
    im->layout = to;
}

int vkc_upload_image(VkcCtx *c, VkcImage *im, const void *pixels, size_t bytes) {
    VkcBuffer st;
    if (vkc_buffer_create(c, &st, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 1) != 0)
        return -1;
    memcpy(st.map, pixels, bytes);
    VkCommandBuffer cb = vkc_cmd_begin(c);
    if (!cb)
        return -1;
    vkc_transition(c, cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy r;
    memset(&r, 0, sizeof r);
    r.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    r.imageSubresource.layerCount = 1;
    r.imageExtent.width = im->w;
    r.imageExtent.height = im->h;
    r.imageExtent.depth = 1;
    c->f.vkCmdCopyBufferToImage(cb, st.buf, im->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    vkc_transition(c, cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    int rc = vkc_cmd_end_submit(c, cb);
    vkc_buffer_destroy(c, &st);
    return rc;
}

int vkc_readback(VkcCtx *c, VkcImage *im, void *out, size_t bytes) {
    VkcBuffer st;
    if (vkc_buffer_create(c, &st, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 1) != 0)
        return -1;
    VkCommandBuffer cb = vkc_cmd_begin(c);
    if (!cb)
        return -1;
    vkc_transition(c, cb, im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy r;
    memset(&r, 0, sizeof r);
    r.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    r.imageSubresource.layerCount = 1;
    r.imageExtent.width = im->w;
    r.imageExtent.height = im->h;
    r.imageExtent.depth = 1;
    c->f.vkCmdCopyImageToBuffer(cb, im->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, st.buf, 1, &r);
    vkc_transition(c, cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    int rc = vkc_cmd_end_submit(c, cb);
    if (rc == 0)
        memcpy(out, st.map, bytes);
    vkc_buffer_destroy(c, &st);
    return rc;
}

/* ------------------------------------------------------------------ passes e pipelines */
VkRenderPass vkc_renderpass(VkcCtx *c, VkFormat color, VkFormat depth, int clear_color, VkImageLayout color_final) {
    VkAttachmentDescription at[2];
    memset(at, 0, sizeof at);
    at[0].format = color;
    at[0].samples = VK_SAMPLE_COUNT_1_BIT;
    at[0].loadOp = clear_color ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    at[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    at[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    at[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    at[0].initialLayout = clear_color ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    at[0].finalLayout = color_final;
    uint32_t n = 1;
    VkAttachmentReference cref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference dref = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    if (depth != VK_FORMAT_UNDEFINED) {
        at[1].format = depth;
        at[1].samples = VK_SAMPLE_COUNT_1_BIT;
        at[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        at[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        at[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        n = 2;
    }
    VkSubpassDescription sp;
    memset(&sp, 0, sizeof sp);
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1;
    sp.pColorAttachments = &cref;
    sp.pDepthStencilAttachment = depth != VK_FORMAT_UNDEFINED ? &dref : NULL;
    VkSubpassDependency dep[2];
    memset(dep, 0, sizeof dep);
    dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dep[0].dstSubpass = 0;
    dep[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                          VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                           VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                           VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dep[1].srcSubpass = 0;
    dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    VkRenderPassCreateInfo ri;
    memset(&ri, 0, sizeof ri);
    ri.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ri.attachmentCount = n;
    ri.pAttachments = at;
    ri.subpassCount = 1;
    ri.pSubpasses = &sp;
    ri.dependencyCount = 2;
    ri.pDependencies = dep;
    VkRenderPass rp = VK_NULL_HANDLE;
    c->f.vkCreateRenderPass(c->dev, &ri, NULL, &rp);
    return rp;
}

VkFramebuffer vkc_framebuffer(VkcCtx *c, VkRenderPass rp, VkImageView color, VkImageView depth, uint32_t w, uint32_t h) {
    VkImageView v[2] = {color, depth};
    VkFramebufferCreateInfo fi;
    memset(&fi, 0, sizeof fi);
    fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass = rp;
    fi.attachmentCount = depth ? 2 : 1;
    fi.pAttachments = v;
    fi.width = w;
    fi.height = h;
    fi.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    c->f.vkCreateFramebuffer(c->dev, &fi, NULL, &fb);
    return fb;
}

static VkShaderModule make_module(VkcCtx *c, const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo mi;
    memset(&mi, 0, sizeof mi);
    mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    mi.codeSize = bytes;
    mi.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    c->f.vkCreateShaderModule(c->dev, &mi, NULL, &m);
    return m;
}

int vkc_pipeline_create(VkcCtx *c, VkcPipeline *p, const VkcPipelineDesc *d, VkRenderPass rp) {
    memset(p, 0, sizeof *p);
    p->rp = rp;
    p->vs = make_module(c, d->vs, d->vs_size);
    p->fs = make_module(c, d->fs, d->fs_size);
    if (!p->vs || !p->fs)
        return -1;
    VkDescriptorSetLayoutBinding bind[4];
    memset(bind, 0, sizeof bind);
    uint32_t ns = d->n_samplers > 4 ? 4 : d->n_samplers;
    for (uint32_t i = 0; i < ns; i++) {
        bind[i].binding = i;
        bind[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bind[i].descriptorCount = 1;
        bind[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dl;
    memset(&dl, 0, sizeof dl);
    dl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dl.bindingCount = ns;
    dl.pBindings = bind;
    c->f.vkCreateDescriptorSetLayout(c->dev, &dl, NULL, &p->dsl);
    VkPushConstantRange pr = {VK_SHADER_STAGE_VERTEX_BIT, 0, d->push_size};
    VkPipelineLayoutCreateInfo pl;
    memset(&pl, 0, sizeof pl);
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &p->dsl;
    pl.pushConstantRangeCount = d->push_size ? 1 : 0;
    pl.pPushConstantRanges = &pr;
    c->f.vkCreatePipelineLayout(c->dev, &pl, NULL, &p->layout);

    VkPipelineShaderStageCreateInfo st[2];
    memset(st, 0, sizeof st);
    st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    st[0].module = p->vs;
    st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    st[1].module = p->fs;
    st[1].pName = "main";
    VkVertexInputBindingDescription vb = {0, sizeof(VkcVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription va[3] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                               {1, 0, VK_FORMAT_R32G32_SFLOAT, 8},
                                               {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16}};
    VkPipelineVertexInputStateCreateInfo vi;
    memset(&vi, 0, sizeof vi);
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &vb;
    vi.vertexAttributeDescriptionCount = 3;
    vi.pVertexAttributeDescriptions = va;
    VkPipelineInputAssemblyStateCreateInfo ia;
    memset(&ia, 0, sizeof ia);
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp;
    memset(&vp, 0, sizeof vp);
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs;
    memset(&rs, 0, sizeof rs);
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms;
    memset(&ms, 0, sizeof ms);
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds;
    memset(&ds, 0, sizeof ds);
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = d->depth_test ? VK_TRUE : VK_FALSE;
    ds.depthWriteEnable = d->depth_write ? VK_TRUE : VK_FALSE;
    ds.depthCompareOp = d->depth_op;
    VkPipelineColorBlendAttachmentState cba;
    memset(&cba, 0, sizeof cba);
    cba.blendEnable = d->blend ? VK_TRUE : VK_FALSE;
    cba.srcColorBlendFactor = d->src_c;
    cba.dstColorBlendFactor = d->dst_c;
    cba.colorBlendOp = d->op_c;
    cba.srcAlphaBlendFactor = d->src_a;
    cba.dstAlphaBlendFactor = d->dst_a;
    cba.alphaBlendOp = d->op_a;
    cba.colorWriteMask = d->color_mask;
    VkPipelineColorBlendStateCreateInfo cb;
    memset(&cb, 0, sizeof cb);
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy;
    memset(&dy, 0, sizeof dy);
    dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo gi;
    memset(&gi, 0, sizeof gi);
    gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gi.stageCount = 2;
    gi.pStages = st;
    gi.pVertexInputState = &vi;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &dy;
    gi.layout = p->layout;
    gi.renderPass = rp;
    VkResult r = c->f.vkCreateGraphicsPipelines(c->dev, VK_NULL_HANDLE, 1, &gi, NULL, &p->pipe);
    return r == VK_SUCCESS ? 0 : -1;
}

void vkc_pipeline_destroy(VkcCtx *c, VkcPipeline *p) {
    if (p->pipe)
        c->f.vkDestroyPipeline(c->dev, p->pipe, NULL);
    if (p->layout)
        c->f.vkDestroyPipelineLayout(c->dev, p->layout, NULL);
    if (p->dsl)
        c->f.vkDestroyDescriptorSetLayout(c->dev, p->dsl, NULL);
    if (p->vs)
        c->f.vkDestroyShaderModule(c->dev, p->vs, NULL);
    if (p->fs)
        c->f.vkDestroyShaderModule(c->dev, p->fs, NULL);
    memset(p, 0, sizeof *p);
}

VkDescriptorPool vkc_desc_pool(VkcCtx *c, uint32_t sets, uint32_t samplers) {
    VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, samplers};
    VkDescriptorPoolCreateInfo pi;
    memset(&pi, 0, sizeof pi);
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = sets;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &ps;
    VkDescriptorPool dp = VK_NULL_HANDLE;
    c->f.vkCreateDescriptorPool(c->dev, &pi, NULL, &dp);
    return dp;
}

VkDescriptorSet vkc_desc_set(VkcCtx *c, VkDescriptorPool pool, VkDescriptorSetLayout dsl, VkImageView *views, VkSampler *samplers, uint32_t n) {
    VkDescriptorSetAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &dsl;
    VkDescriptorSet ds = VK_NULL_HANDLE;
    if (c->f.vkAllocateDescriptorSets(c->dev, &ai, &ds) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    VkDescriptorImageInfo ii[4];
    VkWriteDescriptorSet w[4];
    memset(w, 0, sizeof w);
    if (n > 4)
        n = 4;
    for (uint32_t i = 0; i < n; i++) {
        ii[i].sampler = samplers[i];
        ii[i].imageView = views[i];
        ii[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = ds;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &ii[i];
    }
    c->f.vkUpdateDescriptorSets(c->dev, n, w, 0, NULL);
    return ds;
}

/* ------------------------------------------------------------------ swapchain */
int vkc_swapchain_create(VkcCtx *c, VkcSwapchain *s, uint32_t want_w, uint32_t want_h) {
    memset(s, 0, sizeof *s);
    VkSurfaceCapabilitiesKHR caps;
    if (c->f.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(c->pd, c->surface, &caps) != VK_SUCCESS)
        return -1;
    uint32_t nf = 0;
    c->f.vkGetPhysicalDeviceSurfaceFormatsKHR(c->pd, c->surface, &nf, NULL);
    if (nf == 0)
        return -1;
    if (nf > 16)
        nf = 16;
    VkSurfaceFormatKHR fm[16];
    c->f.vkGetPhysicalDeviceSurfaceFormatsKHR(c->pd, c->surface, &nf, fm);
    VkSurfaceFormatKHR pick = fm[0];
    for (uint32_t i = 0; i < nf; i++)
        if (fm[i].format == VK_FORMAT_R8G8B8A8_UNORM || fm[i].format == VK_FORMAT_B8G8R8A8_UNORM) {
            pick = fm[i];
            break;
        }
    s->fmt = pick.format;
    s->mode = VK_PRESENT_MODE_FIFO_KHR;
    if (caps.currentExtent.width != 0xFFFFFFFFu) {
        s->ext = caps.currentExtent;
    } else {
        s->ext.width = want_w < caps.minImageExtent.width ? caps.minImageExtent.width : (want_w > caps.maxImageExtent.width ? caps.maxImageExtent.width : want_w);
        s->ext.height = want_h < caps.minImageExtent.height ? caps.minImageExtent.height : (want_h > caps.maxImageExtent.height ? caps.maxImageExtent.height : want_h);
    }
    if (!s->ext.width || !s->ext.height)
        return -1;
    uint32_t cnt = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && cnt > caps.maxImageCount)
        cnt = caps.maxImageCount;
    VkCompositeAlphaFlagBitsKHR ca = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & ca)) {
        for (uint32_t b = 1; b <= 8; b <<= 1)
            if (caps.supportedCompositeAlpha & b) {
                ca = (VkCompositeAlphaFlagBitsKHR)b;
                break;
            }
    }
    VkSwapchainCreateInfoKHR si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    si.surface = c->surface;
    si.minImageCount = cnt;
    si.imageFormat = pick.format;
    si.imageColorSpace = pick.colorSpace;
    si.imageExtent = s->ext;
    si.imageArrayLayers = 1;
    si.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    si.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    /* IDENTITY quando der: a apresentacao copia a imagem (blit) e nao a gira; o sistema gira se a tela estiver virada */
    si.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
    si.compositeAlpha = ca;
    si.presentMode = s->mode;
    si.clipped = VK_TRUE;
    if (c->f.vkCreateSwapchainKHR(c->dev, &si, NULL, &s->sc) != VK_SUCCESS)
        return -1;
    s->count = 8;
    c->f.vkGetSwapchainImagesKHR(c->dev, s->sc, &s->count, s->images);
    return 0;
}

void vkc_swapchain_destroy(VkcCtx *c, VkcSwapchain *s) {
    if (s->sc)
        c->f.vkDestroySwapchainKHR(c->dev, s->sc, NULL);
    memset(s, 0, sizeof *s);
}
