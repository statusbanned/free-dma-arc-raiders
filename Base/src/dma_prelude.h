#pragma once
#include <Windows.h>
typedef LONG NTSTATUS;
// Upstream relies on transitive STL includes. Make those dependencies explicit.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>
#include <thread>
