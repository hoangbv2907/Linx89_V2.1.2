// [2026-12-14 R62] Bản tin có nhiều remote field (tối đa 4): mỗi trường một dòng nhập trên màn hình.
// Nội dung của một lượt in = giá trị các trường THEO THỨ TỰ 157D trả về, nối bằng ký tự 0x1F (không gõ được từ bàn phím).
// Nội dung cũ (một chuỗi, không có 0x1F) = giá trị của trường thứ nhất -> file lưu / lệnh cũ vẫn dùng được.
#pragma once
#include <string>
#include <vector>

constexpr int kMaxRemoteFields = 4;     // phần mềm hỗ trợ tối đa 4 trường / bản tin
constexpr wchar_t kFieldSep = L'\x1F';

// Một remote field của bản tin hiện hành (157D): tên + số ký tự bắt buộc.
struct RemoteFieldSpec {
    std::wstring name;
    int maxChars = 0;
    bool operator==(const RemoteFieldSpec& o) const { return name == o.name && maxChars == o.maxChars; }
};

inline std::wstring JoinFieldValues(const std::vector<std::wstring>& values) {
    std::wstring s;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) s += kFieldSep;
        s += values[i];
    }
    return s;
}

inline std::vector<std::wstring> SplitFieldValues(const std::wstring& s) {
    std::vector<std::wstring> v(1);
    for (wchar_t c : s) {
        if (c == kFieldSep) v.emplace_back();
        else v.back() += c;
    }
    return v;
}

// Dạng chuẩn để so sánh hai nội dung: bỏ khoảng trắng cuối mỗi trường (máy đệm khoảng trắng) và các trường rỗng ở cuối.
inline std::wstring NormalizeFieldValues(const std::wstring& s) {
    std::vector<std::wstring> v = SplitFieldValues(s);
    for (auto& x : v) while (!x.empty() && x.back() == L' ') x.pop_back();
    while (v.size() > 1 && v.back().empty()) v.pop_back();
    return JoinFieldValues(v);
}

inline bool SameFieldValues(const std::wstring& a, const std::wstring& b) {
    return NormalizeFieldValues(a) == NormalizeFieldValues(b);
}

// Hiển thị gọn cho nhật ký: "ABC | 123"
inline std::wstring DescribeFieldValues(const std::wstring& s) {
    std::wstring out;
    const auto v = SplitFieldValues(s);
    for (size_t i = 0; i < v.size(); ++i) { if (i) out += L" | "; out += v[i]; }
    return out;
}
