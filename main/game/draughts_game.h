#pragma once
#include <cstdint>
namespace game {
void init();
void update(uint32_t now_ms);
void draw();
bool wants_exit();
}
