// i18n.h - tiny full-string localisation layer (English source -> Simplified Chinese).
#pragma once
#include <string>

extern int gLang; // 0 = English, 1 = 简体中文
inline bool isZh() { return gLang == 1; }

const char* T(const char* en);
std::string T(const std::string& en);
