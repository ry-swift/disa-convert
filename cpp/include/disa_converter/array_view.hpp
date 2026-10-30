#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace disa_converter {

// 只借用连续存储；持有视图期间，调用方必须保证原容器存活且不重新分配。
template <typename T>
class ArrayView {
 public:
  constexpr ArrayView() noexcept = default;
  constexpr ArrayView(const T* data, std::size_t size) noexcept : data_(data), size_(size) {}

  template <std::size_t N>
  constexpr ArrayView(const T (&data)[N]) noexcept : data_(data), size_(N) {}

  template <std::size_t N>
  constexpr ArrayView(const std::array<T, N>& data) noexcept : data_(data.data()), size_(N) {}

  template <typename Allocator>
  ArrayView(const std::vector<T, Allocator>& data) noexcept : data_(data.data()), size_(data.size()) {}

  constexpr const T* data() const noexcept { return data_; }
  constexpr std::size_t size() const noexcept { return size_; }
  constexpr bool empty() const noexcept { return size_ == 0; }
  constexpr const T* begin() const noexcept { return data_; }
  constexpr const T* end() const noexcept { return size_ ? data_ + size_ : data_; }
  constexpr const T& operator[](std::size_t index) const noexcept { return data_[index]; }
  constexpr const T& front() const noexcept { return data_[0]; }
  constexpr const T& back() const noexcept { return data_[size_ - 1]; }

 private:
  const T* data_ = nullptr;
  std::size_t size_ = 0;
};

}  // namespace disa_converter
