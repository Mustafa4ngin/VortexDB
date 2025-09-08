#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <functional>
#include <cmath>
#include <chrono>
#include <sstream>

namespace tundra {
namespace test {

struct TestCase {
    std::string name;
    std::function<void()> func;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

inline int& fail_count() {
    static int n = 0;
    return n;
}

inline int& pass_count() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) {
        registry().push_back({name, std::move(fn)});
    }
};

inline int run_all() {
    fail_count() = 0;
    pass_count() = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (auto& tc : registry()) {
        int before = fail_count();
        try {
            tc.func();
        } catch (const std::exception& e) {
            std::cerr << "  EXCEPTION in " << tc.name << ": " << e.what() << std::endl;
            fail_count()++;
        } catch (...) {
            std::cerr << "  UNKNOWN EXCEPTION in " << tc.name << std::endl;
            fail_count()++;
        }
        if (fail_count() == before) {
            std::cout << "  PASS: " << tc.name << std::endl;
            pass_count()++;
        } else {
            std::cerr << "  FAIL: " << tc.name << std::endl;
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "\n" << pass_count() << "/" << registry().size()
              << " tests passed (" << ms << " ms)" << std::endl;
    return fail_count() > 0 ? 1 : 0;
}

} // namespace test
} // namespace tundra

#define TEST(name) \
    static void test_fn_##name(); \
    static tundra::test::Registrar reg_##name(#name, test_fn_##name); \
    static void test_fn_##name()

#define ASSERT_TRUE(expr) \
    do { if (!(expr)) { \
        std::cerr << "    ASSERT_TRUE failed: " << #expr \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_FALSE(expr) ASSERT_TRUE(!(expr))

#define ASSERT_EQ(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
        std::cerr << "    ASSERT_EQ failed: " << #a << " == " << #b \
                  << " (" << _a << " vs " << _b << ")" \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_NE(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a != _b)) { \
        std::cerr << "    ASSERT_NE failed: " << #a << " != " << #b \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_LT(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a < _b)) { \
        std::cerr << "    ASSERT_LT failed: " << #a << " < " << #b \
                  << " (" << _a << " vs " << _b << ")" \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_LE(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a <= _b)) { \
        std::cerr << "    ASSERT_LE failed: " << #a << " <= " << #b \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_GT(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a > _b)) { \
        std::cerr << "    ASSERT_GT failed: " << #a << " > " << #b \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_GE(a, b) \
    do { auto _a = (a); auto _b = (b); if (!(_a >= _b)) { \
        std::cerr << "    ASSERT_GE failed: " << #a << " >= " << #b \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_NEAR(a, b, eps) \
    do { auto _a = (a); auto _b = (b); if (std::abs(_a - _b) >= (eps)) { \
        std::cerr << "    ASSERT_NEAR failed: |" << _a << " - " << _b \
                  << "| >= " << (eps) \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define ASSERT_THROW(expr, exc_type) \
    do { bool caught = false; try { expr; } \
    catch (const exc_type&) { caught = true; } \
    catch (...) {} \
    if (!caught) { \
        std::cerr << "    ASSERT_THROW failed: expected " << #exc_type \
                  << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
        tundra::test::fail_count()++; return; \
    } } while(0)

#define RUN_ALL_TESTS() \
    int main() { return tundra::test::run_all(); }
