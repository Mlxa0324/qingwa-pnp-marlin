// 独立验证命令、空闲状态和单次运动块的组合；不访问真实主控。
#include "../Marlin/src/feature/fly_position_runtime.h"
#include <cassert>

int main() {
  // runtime 是独立固件任务状态，command 为待执行的 M799 请求。
  FlyPositionRuntime runtime;
  FlyPositionCommand command{};
  assert(FlyPositionCommand::parse("M799 T17 P2 A0 S0 E10 C5", command));
  assert(!runtime.execute(command, false, 0, 0, 0));
  assert(!runtime.execute(command, true, 1, 0, 0));
  assert(runtime.execute(command, true, 0, 0, 0));
  assert(runtime.waiting_for_block());
  assert(!runtime.execute(command, true, 0, 0, 0));

  // block 是模拟规划块身份；事件在块内只登记一次。
  const uintptr_t block = 0x100;
  assert(runtime.bind(block, FlyPositionSession::Axis::X, 0, 10, false));
  assert(runtime.observe(block, 5));
  // event 是取出的任务、轴和指令步数。
  FlyPositionSession::Event event{};
  assert(runtime.take(event));
  assert(event.task_id == 17 && event.point_id == 2 && event.step == 5);
  assert(!runtime.observe(block, 10));
  assert(runtime.end_block(block, 10));
  assert(runtime.finish());
  assert(!runtime.execute(command, true, 0, 0, 0));

  // 新任务需要更大的任务号；取消后也不能复用旧号。
  assert(FlyPositionCommand::parse("M799 T18 P0 A1 S10 E0 C5", command));
  assert(runtime.execute(command, true, 0, 10, 0));
  assert(FlyPositionCommand::parse("M799 Q1", command));
  assert(runtime.execute(command, false, 0, 10, 0));
  assert(FlyPositionCommand::parse("M799 T18 P0 A1 S10 E0 C5", command));
  assert(!runtime.execute(command, true, 0, 10, 0));
  assert(!runtime.take(event));

  // 装载后 5 秒没有运动块必须过期；毫秒计数回绕也不能延长任务。
  assert(FlyPositionCommand::parse("M799 T19 P0 A1 S10 E0 C5", command));
  assert(runtime.execute(command, true, 0, 10, UINT32_MAX - 1000));
  assert(!runtime.expire(uint32_t(UINT32_MAX - 1000 + 4999U)));
  assert(runtime.expire(uint32_t(UINT32_MAX - 1000 + 5000U)));
  assert(runtime.failed() && !runtime.waiting_for_block());
  assert(runtime.fault() == FlyPositionRuntime::Fault::timeout);
  assert(!runtime.bind(block, FlyPositionSession::Axis::Y, 10, 0, false));
  assert(FlyPositionCommand::parse("M799 Q1", command));
  assert(runtime.execute(command, false, 0, 10, 5000));
  assert(runtime.fault() == FlyPositionRuntime::Fault::none);
  assert(FlyPositionCommand::parse("M799 T20 P0 A1 S10 E0 C5", command));
  assert(runtime.execute(command, true, 0, 10, 6000));
  assert(!runtime.bind(block, FlyPositionSession::Axis::Y, 10, 1, false));
  assert(runtime.fault() == FlyPositionRuntime::Fault::invalid);
  return 0;
}
