#pragma once

#if defined(_WIN32) || defined(__CYGWIN__)
#ifdef LUI_BUILDING_SHARED
#define LUI_API __declspec(dllexport)
#else
#define LUI_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#define LUI_API __attribute__((visibility("default")))
#else
#define LUI_API
#endif
