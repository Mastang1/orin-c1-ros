#include "r680a_frame_board/frame_board.hpp"

#include <exception>
#include <iostream>
#include <memory>

int main(int argc, char ** argv)
{
  try {
    rclcpp::init(argc, argv);
    auto board = std::make_shared<r680a::FrameBoard>();
    rclcpp::spin(board);
    board->stop();
    if (rclcpp::ok()) {
      rclcpp::shutdown();
    }
    return 0;
  } catch (const std::exception & e) {
    std::cerr << "frame_board_node: " << e.what() << std::endl;
    if (rclcpp::ok()) {
      rclcpp::shutdown();
    }
    return 1;
  }
}
