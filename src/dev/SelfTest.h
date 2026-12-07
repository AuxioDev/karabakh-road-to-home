#pragma once

// Deterministic gameplay checks with a fixed dt and no window (--selftest).
namespace SelfTest {
    int Run();   // number of failed checks
}
