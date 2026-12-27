#include <stdarg.h>
#include <stdio.h>
#include <jni.h>
typedef struct ANativeWindow ANativeWindow;
int __android_log_print(int p, const char *t, const char *f, ...) { (void)p;(void)t;(void)f; return 0; }
void ANativeWindow_release(ANativeWindow *w) { (void)w; }
ANativeWindow *ANativeWindow_fromSurface(JNIEnv *e, jobject s) { (void)e;(void)s; return 0; }
