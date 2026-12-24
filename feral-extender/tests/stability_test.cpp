#include "stability.h"
#include <cassert>
#include <thread>

int main() {
  using namespace ironstats;
  assert(Read() == Snapshot{});
  sites[0].address = 123;
  sites[0].name = "example";
  site_count = 1;
  Wall(Timer, InvalidObject);
  Wall(Pool, InvalidTable);
  Wall(Dispatch, BadCall, 456);
  Wall(Dispatch, BadWrapped, 123);
  auto before = Read();
  assert(before.Firewall() == 4 && before.blocks[0] == 1);
  assert(before.values[BadCall] == 1 && before.values[BadWrapped] == 1);
  auto repeat = [] {
    for (int i = 0; i < 10000; ++i) Wall(Timer, BadCall, 123);
  };
  std::thread worker(repeat);
  repeat();
  worker.join();
  Record(ResizeSuppressed, 2);
  Record(ViewportRestored);
  const auto after = Read();
  assert(after.Firewall() == 20004 && after.blocks[0] == 20001);
  assert(after.values[ResizeSuppressed] == 2 && after.values[ViewportRestored] == 1);
  assert(before != after && Read() == after);
}
