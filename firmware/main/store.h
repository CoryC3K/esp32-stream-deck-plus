// Settings kept in flash.
#pragma once
#include <string>
void store_init();
std::string store_get(const char* key);
bool store_set(const char* key, const std::string& value);  // "" erases
