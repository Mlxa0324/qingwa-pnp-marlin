// 验证中断适配器对单轴运动、异常运动和任务完成的隔离。
#include "../Marlin/src/feature/fly_position_adapter.h"
#include <cassert>
#include <climits>

int main() {
  // adapter 是模拟中断和主循环共享的任务适配器，command 为单次过镜请求。
  FlyPositionAdapter adapter;
  FlyPositionCommand command{};
  assert(FlyPositionCommand::parse("M799 T1 P4 A0 S0 E10 C5", command));
  assert(adapter.execute(command, true, 0, 0, 0));
  assert(adapter.begin_block(1, 0, 0, 10, 0, false));
  assert(adapter.step(1, 4, 0));
  assert(adapter.step(1, 5, 0));
  // event 为主循环取出的跨点记录。
  FlyPositionSession::Event event{};
  assert(adapter.take(event) && event.task_id == 1 && event.step == 5);
  assert(adapter.step(1, 10, 0));
  assert(adapter.end_block(1, 10, 0));
  assert(adapter.finish());
  assert(adapter.begin_block(2, 10, 0, 0, 1, false));

  // 多轴、端点溢出和同步块均必须锁存异常，禁止继续发送步进。
  assert(FlyPositionCommand::parse("M799 T2 P0 A0 S0 E10 C5", command));
  assert(adapter.execute(command, true, 0, 0, 0));
  assert(!adapter.begin_block(3, 0, 0, 10, 1, false));
  assert(adapter.failed() && !adapter.step(3, 1, 0));
  adapter.cancel();
  assert(FlyPositionCommand::parse("M799 T3 P0 A0 S2147483640 E2147483647 C2147483647", command));
  assert(adapter.execute(command, true, INT32_MAX - 7, 0, 0));
  assert(!adapter.begin_block(4, INT32_MAX - 7, 0, 8, 0, false));
  adapter.cancel();
  assert(FlyPositionCommand::parse("M799 T4 P0 A1 S10 E0 C5", command));
  assert(adapter.execute(command, true, 0, 10, 0));
  assert(!adapter.sync_block());
  assert(adapter.failed());
  adapter.cancel();

  // 即使事件已取走，完成块后的额外排队块也不能冒充同一条单段路径。
  assert(FlyPositionCommand::parse("M799 T5 P0 A0 S0 E10 C5", command));
  assert(adapter.execute(command, true, 0, 0, 0));
  assert(adapter.begin_block(5, 0, 0, 10, 0, false));
  assert(adapter.step(5, 5, 0));
  assert(adapter.take(event));
  assert(adapter.step(5, 10, 0));
  assert(adapter.end_block(5, 10, 0));
  assert(!adapter.begin_block(6, 10, 0, 10, 0, false));
  assert(adapter.failed());
  return 0;
}
