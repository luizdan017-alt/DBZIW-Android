#pragma once
enum { ANDROID_LOG_INFO = 4 };
int __android_log_print(int prio, const char *tag, const char *fmt, ...);
