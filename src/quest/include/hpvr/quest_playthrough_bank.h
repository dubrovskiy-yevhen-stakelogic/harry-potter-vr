#pragma once

// Text banks for the simulator hooks' SaveState / RestoreState: one
// magic word, then space-separated fields (strings quoted, floats with 9
// digits so a bank restores bit for bit). Readers fail on any parse error and
// on trailing data, so a hook never adopts half a bank.

#include <array>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace hpvr::quest::playthrough::bank {

class Writer {
public:
    explicit Writer(std::string_view magic) {
        out_.imbue(std::locale::classic());
        out_ << std::setprecision(9) << magic;
    }
    template <class T> Writer& operator<<(const T& value) { Put(value); return *this; }
    [[nodiscard]] std::string str() const { return out_.str(); }

private:
    void Put(const std::string& v) { out_ << ' ' << std::quoted(v); }
    void Put(std::string_view v) { Put(std::string(v)); }
    void Put(const char* v) { Put(std::string(v)); }
    void Put(bool v) { out_ << ' ' << (v ? 1 : 0); }
    template <class T> requires std::is_arithmetic_v<T> void Put(T v) {
        if constexpr (sizeof(T) == 1) out_ << ' ' << static_cast<int>(v);
        else out_ << ' ' << v;
    }
    template <class T, std::size_t N> void Put(const std::array<T, N>& v) { for (const auto& x : v) Put(x); }
    template <class T> void Put(const std::vector<T>& v) { out_ << ' ' << v.size(); for (const auto& x : v) Put(x); }
    template <class T> void Put(const std::set<T>& v) { out_ << ' ' << v.size(); for (const auto& x : v) Put(x); }
    template <class K, class V> void Put(const std::map<K, V>& v) {
        out_ << ' ' << v.size();
        for (const auto& [k, x] : v) { Put(k); Put(x); }
    }
    template <class T> void Put(const std::optional<T>& v) { Put(v.has_value()); if (v) Put(*v); }
    std::ostringstream out_;
};

class Reader {
public:
    Reader(std::string_view text, std::string_view magic) : in_{std::string(text)} {
        in_.imbue(std::locale::classic());
        std::string word;
        ok_ = bool(in_ >> word) && word == magic;
    }
    template <class T> Reader& operator>>(T& value) { if (ok_) ok_ = Get(value); return *this; }
    // True when every field parsed and nothing follows.
    [[nodiscard]] bool done() {
        if (!ok_) return false;
        in_ >> std::ws;
        return in_.eof();
    }
    [[nodiscard]] bool ok() const { return ok_; }

private:
    static constexpr std::size_t kMaxItems = 1U << 20;
    bool Get(std::string& v) { return bool(in_ >> std::quoted(v)); }
    bool Get(bool& v) { int b = 0; if (!(in_ >> b) || (b != 0 && b != 1)) return false; v = b != 0; return true; }
    template <class T> requires std::is_arithmetic_v<T> bool Get(T& v) {
        if constexpr (sizeof(T) == 1) { int x = 0; if (!(in_ >> x) || x < 0 || x > 255) return false; v = static_cast<T>(x); return true; }
        else return bool(in_ >> v);
    }
    template <class T, std::size_t N> bool Get(std::array<T, N>& v) { for (auto& x : v) if (!Get(x)) return false; return true; }
    template <class T> bool Get(std::vector<T>& v) {
        std::size_t n = 0;
        if (!(in_ >> n) || n > kMaxItems) return false;
        v.assign(n, T{});
        for (auto& x : v) if (!Get(x)) return false;
        return true;
    }
    template <class T> bool Get(std::set<T>& v) {
        std::size_t n = 0;
        if (!(in_ >> n) || n > kMaxItems) return false;
        v.clear();
        for (std::size_t i = 0; i < n; ++i) { T x{}; if (!Get(x)) return false; v.insert(std::move(x)); }
        return true;
    }
    template <class K, class V> bool Get(std::map<K, V>& v) {
        std::size_t n = 0;
        if (!(in_ >> n) || n > kMaxItems) return false;
        v.clear();
        for (std::size_t i = 0; i < n; ++i) {
            K k{};
            V x{};
            if (!Get(k) || !Get(x)) return false;
            v[std::move(k)] = std::move(x);
        }
        return true;
    }
    template <class T> bool Get(std::optional<T>& v) {
        bool has = false;
        if (!Get(has)) return false;
        if (!has) { v.reset(); return true; }
        T x{};
        if (!Get(x)) return false;
        v = std::move(x);
        return true;
    }
    std::istringstream in_;
    bool ok_{};
};

}  // namespace hpvr::quest::playthrough::bank
