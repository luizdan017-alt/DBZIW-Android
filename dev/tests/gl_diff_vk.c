/* a versao vkgl das MESMAS cenas: os nomes gl* viram vkgl_gl* (vkgl_rename.h) */
#include "../../native/vk/vkgl_rename.h"
#include "../../native/vk/vkgl.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#define SCENE_VK 1
#define SCENE_FN scene_vk
#define SCENE_SET_TEXTS set_texts_vk
#include "gl_scene.inc"
