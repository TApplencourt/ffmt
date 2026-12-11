#include "negative.hpp"
int main() {
  volatile char text[] = "hello";
  NEG_EXPECT_REJECTED("{}", text);
}
