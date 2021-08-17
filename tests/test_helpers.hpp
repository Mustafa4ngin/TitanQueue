#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <functional>
#include <sstream>
#include <cmath>
#include <chrono>

namespace titantest {

struct TestResult {
    std::string name;
    bool passed;
    std::string message;
    double elapsed_ms;
};

class TestRunner {
public:
    static TestRunner& instance() {
        static TestRunner runner;
        return runner;
    }

    void register_test(const std::string& suite, const std::string& name,
                       std::function<void()> fn) {
        tests_.push_back({suite + "::" + name, fn});
    }

    int run_all() {
        int passed = 0, failed = 0;
        std::vector<TestResult> failures;

        std::cout << "========================================\n";
        std::cout << " TitanQueue Test Suite\n";
        std::cout << "========================================\n\n";

        for (auto& [name, fn] : tests_) {
            current_test_ = name;
            current_passed_ = true;
            current_msg_.clear();

            auto start = std::chrono::high_resolution_clock::now();
            try {
                fn();
            } catch (const std::exception& e) {
                current_passed_ = false;
                current_msg_ = std::string("EXCEPTION: ") + e.what();
            } catch (...) {
                current_passed_ = false;
                current_msg_ = "UNKNOWN EXCEPTION";
            }
            auto end = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start).count();

            if (current_passed_) {
                ++passed;
                std::cout << "  [PASS] " << name << " (" << ms << " ms)\n";
            } else {
                ++failed;
                std::cout << "  [FAIL] " << name << " (" << ms << " ms)\n";
                if (!current_msg_.empty()) {
                    std::cout << "         " << current_msg_ << "\n";
                }
                failures.push_back({name, false, current_msg_, ms});
            }
        }

        std::cout << "\n========================================\n";
        std::cout << " Results: " << passed << " passed, " << failed << " failed, "
                  << (passed + failed) << " total\n";
        std::cout << "========================================\n";

        if (!failures.empty()) {
            std::cout << "\n Failed tests:\n";
            for (auto& f : failures) {
                std::cout << "  - " << f.name;
                if (!f.message.empty()) std::cout << ": " << f.message;
                std::cout << "\n";
            }
        }

        return failed > 0 ? 1 : 0;
    }

    void fail(const std::string& msg) {
        current_passed_ = false;
        current_msg_ = msg;
    }

    bool current_passed() const { return current_passed_; }

private:
    TestRunner() = default;
    std::vector<std::pair<std::string, std::function<void()>>> tests_;
    std::string current_test_;
    bool current_passed_ = true;
    std::string current_msg_;
};

struct TestRegistrar {
    TestRegistrar(const std::string& suite, const std::string& name,
                  std::function<void()> fn) {
        TestRunner::instance().register_test(suite, name, fn);
    }
};

} // namespace titantest

#define TITAN_TEST(suite, name)                                         \
    static void titan_test_##suite##_##name();                          \
    static titantest::TestRegistrar titan_reg_##suite##_##name(         \
        #suite, #name, titan_test_##suite##_##name);                    \
    static void titan_test_##suite##_##name()

#define TITAN_ASSERT(expr)                                              \
    do {                                                                \
        if (!(expr)) {                                                  \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": " << #expr;       \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_EQ(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (va_ != vb_) {                                               \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " == " << #b << " (got " << va_               \
                << " vs " << vb_ << ")";                                \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_NE(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (va_ == vb_) {                                               \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " != " << #b << " (both " << va_ << ")";      \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_LT(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (!(va_ < vb_)) {                                             \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " < " << #b << " (got " << va_                \
                << " >= " << vb_ << ")";                                \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_LE(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (!(va_ <= vb_)) {                                            \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " <= " << #b << " (got " << va_               \
                << " > " << vb_ << ")";                                 \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_GT(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (!(va_ > vb_)) {                                             \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " > " << #b << " (got " << va_                \
                << " <= " << vb_ << ")";                                \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_GE(a, b)                                           \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (!(va_ >= vb_)) {                                            \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": "                  \
                << #a << " >= " << #b << " (got " << va_               \
                << " < " << vb_ << ")";                                 \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_NEAR(a, b, eps)                                    \
    do {                                                                \
        auto va_ = (a); auto vb_ = (b);                                \
        if (std::fabs(va_ - vb_) > (eps)) {                            \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": |"                 \
                << #a << " - " << #b << "| <= " << #eps                \
                << " (got |" << va_ << " - " << vb_ << "| = "          \
                << std::fabs(va_ - vb_) << ")";                        \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_THROWS(expr, ExType)                               \
    do {                                                                \
        bool caught_ = false;                                           \
        try { expr; } catch (const ExType&) { caught_ = true; }        \
        catch (...) {}                                                  \
        if (!caught_) {                                                 \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": expected "         \
                << #ExType << " from: " << #expr;                       \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_NO_THROW(expr)                                     \
    do {                                                                \
        try { expr; } catch (const std::exception& e_) {               \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": unexpected "       \
                << "exception: " << e_.what();                          \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        } catch (...) {                                                 \
            std::ostringstream oss;                                     \
            oss << __FILE__ << ":" << __LINE__ << ": unexpected "       \
                << "unknown exception";                                 \
            titantest::TestRunner::instance().fail(oss.str());          \
            return;                                                     \
        }                                                               \
    } while (0)

#define TITAN_ASSERT_TRUE(expr) TITAN_ASSERT(expr)
#define TITAN_ASSERT_FALSE(expr) TITAN_ASSERT(!(expr))
