/* a versao GL de verdade das cenas */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#define SCENE_FN scene_gl
#define SCENE_SET_TEXTS set_texts_gl
#include "gl_scene.inc"
void gl_scene_init_hidden(void) {
    glGenTextures(1, &hidden_tex);
    glBindTexture(GL_TEXTURE_2D, hidden_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SW, SH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &hidden_fb);
    glBindFramebuffer(GL_FRAMEBUFFER, hidden_fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hidden_tex, 0);
}
