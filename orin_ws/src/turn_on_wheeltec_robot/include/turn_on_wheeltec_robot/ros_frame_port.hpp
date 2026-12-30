#pragma once
#include <serial/serial.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace r680a {
class RosFramePort final {
public:
  RosFramePort();
  ~RosFramePort() noexcept;
  RosFramePort(const RosFramePort &) = delete;
  RosFramePort & operator=(const RosFramePort &) = delete;
  void setPort(const std::string & port);
  void setBaudrate(std::uint32_t baudrate);
  void setTimeout(serial::Timeout & timeout);
  void open();
  void flushInput();
  bool isOpen() const noexcept;
  std::size_t write(const std::uint8_t * data, std::size_t n);
  std::size_t read(std::uint8_t * data, std::size_t n);
  void close() noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace r680a
