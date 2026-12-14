// Deliberately broken program: writes past the end of an array.
// Only built in the AddressSanitizer build, where CTest expects it to be CAUGHT (exit with error).
// If this test ever "passes" silently, the memory checker is not working.
#include <cstdio>

int main(int argc, char**) {
  int* values = new int[4];
  volatile int index = 4 + (argc - 1);  // one past the end
  values[index] = 42;
  std::printf("ASan did not catch the overflow!\n");
  delete[] values;
  return 0;
}
