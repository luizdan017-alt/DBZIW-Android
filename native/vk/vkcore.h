/* vkcore.h - base do renderizador Vulkan do port (etapa 1: infraestrutura + autoteste).
 * Carrega a libvulkan por dlopen (nada e ligado em tempo de build), cria instancia/dispositivo/fila, e oferece os
 * blocos que o backend do GS vai usar: imagens, buffers, passes de renderizacao, pipelines com mistura/profundidade,
 * descritores, leitura de volta e swapchain. O OpenGL ES continua sendo o renderizador do jogo. */
#ifndef VKCORE_H
#define VKCORE_H

#include <stdint.h>
#include <stddef.h>
#if defined(__ANDROID__) && !defined(VKC_ANDROID)
#define VKC_ANDROID 1
#endif
#define VK_NO_PROTOTYPES
#ifdef VKC_ANDROID
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#include <vulkan/vulkan.h>

#define VKC_GLOBAL_FUNCS(X) \
    X(vkCreateInstance) X(vkEnumerateInstanceLayerProperties) X(vkEnumerateInstanceExtensionProperties)

#define VKC_INSTANCE_FUNCS(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceFeatures) X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceFormatProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) X(vkEnumerateDeviceExtensionProperties) \
    X(vkDestroySurfaceKHR) X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    X(vkCreateDebugUtilsMessengerEXT) X(vkDestroyDebugUtilsMessengerEXT) X(vkCreateHeadlessSurfaceEXT)

#define VKC_DEVICE_FUNCS(X) \
    X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkCreateCommandPool) X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) X(vkFreeCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) \
    X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateBuffer) X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) X(vkBindBufferMemory) X(vkMapMemory) \
    X(vkUnmapMemory) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) \
    X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCreateShaderModule) \
    X(vkDestroyShaderModule) X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
    X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) \
    X(vkCmdBindVertexBuffers) X(vkCmdDraw) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdPushConstants) \
    X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdCopyImage) \
    X(vkCmdClearColorImage) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) X(vkQueuePresentKHR) \
    X(vkCmdBindIndexBuffer) X(vkCmdDrawIndexed) X(vkCmdClearAttachments) X(vkCmdBlitImage) X(vkFreeDescriptorSets)

typedef struct {
#define X(n) PFN_##n n;
    VKC_GLOBAL_FUNCS(X) VKC_INSTANCE_FUNCS(X) VKC_DEVICE_FUNCS(X)
#undef X
} VkcFuncs;

typedef void (*VkcLog)(void *user, const char *line);

typedef struct {
    VkcFuncs f;
    void *lib;
    PFN_vkGetInstanceProcAddr gipa;
    VkInstance inst;
    VkSurfaceKHR surface;
    VkPhysicalDevice pd;
    VkPhysicalDeviceProperties props;
    VkPhysicalDeviceFeatures feats;          /* o que o aparelho oferece */
    VkPhysicalDeviceMemoryProperties mem;
    VkDevice dev;
    VkQueue queue;
    uint32_t qfam;
    VkCommandPool pool;
    int has_swapchain_ext;
    int validation_on;
    int custom_driver;                       /* 1 = a libvulkan veio do opener (driver personalizado) */
    uint32_t validation_msgs;                /* mensagens (erros/avisos) das camadas de validacao */
    VkDebugUtilsMessengerEXT msgr;
    VkSampler samp[2];                       /* 0 = vizinho mais proximo, 1 = linear (ambos com borda repetida na ponta) */
    VkcLog log;
    void *log_user;
} VkcCtx;

typedef struct {
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;
    VkFormat fmt;
    VkImageAspectFlags aspect;
    uint32_t w, h;
    VkImageLayout layout;
} VkcImage;

typedef struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    void *map;
    VkDeviceSize size;
} VkcBuffer;

typedef struct {
    float x, y, u, v, r, g, b, a;            /* a unica disposicao de vertice da etapa 1 (32 bytes) */
} VkcVertex;

typedef struct {
    const uint32_t *vs, *fs;                 /* SPIR-V */
    size_t vs_size, fs_size;                 /* em bytes */
    int blend;                               /* 0 = sem mistura */
    VkBlendFactor src_c, dst_c, src_a, dst_a;
    VkBlendOp op_c, op_a;
    uint32_t color_mask;                     /* VkColorComponentFlags */
    int depth_test, depth_write;
    VkCompareOp depth_op;
    uint32_t n_samplers;                     /* amostradores combinados no conjunto 0 */
    uint32_t push_size;                      /* bytes de push constants no vertex shader */
} VkcPipelineDesc;

typedef struct {
    VkRenderPass rp;
    VkPipelineLayout layout;
    VkDescriptorSetLayout dsl;
    VkPipeline pipe;
    VkShaderModule vs, fs;
} VkcPipeline;

typedef struct {
    VkSwapchainKHR sc;
    VkFormat fmt;
    VkExtent2D ext;
    uint32_t count;
    VkImage images[8];
    VkPresentModeKHR mode;
} VkcSwapchain;

/* contexto */
/* Quem abre a libvulkan no lugar do dlopen comum (um driver personalizado). Devolve o handle do dlopen/dlsym ou NULL
 * (aí o vkc_create usa a libvulkan do sistema e avisa no log). Vale para os proximos vkc_create. */
typedef void *(*VkcOpener)(void *user, const char *libname);
void vkc_set_opener(VkcOpener fn, void *user);

VkcCtx *vkc_create(const char *libname, int validate, int want_surface_ext, VkcLog log, void *user);
void vkc_destroy(VkcCtx *c);
int vkc_pick_device(VkcCtx *c, int need_swapchain);
int vkc_make_device(VkcCtx *c, int need_swapchain);
#ifdef VKC_ANDROID
int vkc_surface_android(VkcCtx *c, void *anativewindow);
#endif
int vkc_surface_headless(VkcCtx *c);
void vkc_logf(VkcCtx *c, const char *fmt, ...);

/* recursos */
int vkc_image_create(VkcCtx *c, VkcImage *im, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect);
void vkc_image_destroy(VkcCtx *c, VkcImage *im);
int vkc_buffer_create(VkcCtx *c, VkcBuffer *b, VkDeviceSize size, VkBufferUsageFlags usage, int host_visible);
void vkc_buffer_destroy(VkcCtx *c, VkcBuffer *b);
VkSampler vkc_sampler(VkcCtx *c, VkFilter filter);
VkCommandBuffer vkc_cmd_begin(VkcCtx *c);
int vkc_cmd_end_submit(VkcCtx *c, VkCommandBuffer cb);
void vkc_transition(VkcCtx *c, VkCommandBuffer cb, VkcImage *im, VkImageLayout to);
int vkc_upload_image(VkcCtx *c, VkcImage *im, const void *pixels, size_t bytes);
int vkc_readback(VkcCtx *c, VkcImage *im, void *out, size_t bytes);   /* a imagem fica em SHADER_READ_ONLY */

/* passes e pipelines */
VkRenderPass vkc_renderpass(VkcCtx *c, VkFormat color, VkFormat depth, int clear_color, VkImageLayout color_final);
VkFramebuffer vkc_framebuffer(VkcCtx *c, VkRenderPass rp, VkImageView color, VkImageView depth, uint32_t w, uint32_t h);
int vkc_pipeline_create(VkcCtx *c, VkcPipeline *p, const VkcPipelineDesc *d, VkRenderPass rp);
void vkc_pipeline_destroy(VkcCtx *c, VkcPipeline *p);
VkDescriptorSet vkc_desc_set(VkcCtx *c, VkDescriptorPool pool, VkDescriptorSetLayout dsl, VkImageView *views, VkSampler *samplers, uint32_t n);
VkDescriptorPool vkc_desc_pool(VkcCtx *c, uint32_t sets, uint32_t samplers);

/* swapchain */
int vkc_swapchain_create(VkcCtx *c, VkcSwapchain *s, uint32_t want_w, uint32_t want_h);
void vkc_swapchain_destroy(VkcCtx *c, VkcSwapchain *s);

#endif
