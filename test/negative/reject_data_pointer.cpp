#include "negative.hpp"
int main() {
  int x = 42;
  NEG_EXPECT_REJECTED("{}", &x);
}
