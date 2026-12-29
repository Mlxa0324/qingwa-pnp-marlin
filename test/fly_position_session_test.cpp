// 独立验证飞拍任务与单段运动的绑定；不模拟真实中断或硬件时序。
#include "../Marlin/src/feature/fly_position_session.h"
#include <cassert>
#include <cstdint>

int main() {
  // session 是本次测试的单槽任务，event 保存取出的事件记录。
  FlyPositionSession session;
  FlyPositionSession::Event event{};
  // first 和 other 是两个不同的模拟规划块身份，不访问真实内存。
  const uintptr_t first = 0x100, other = 0x200;

  // 只接受非零任务、有效单轴及位于起点开区间内的事件点。
  assert(!session.arm(0, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(!session.arm(1, 1, FlyPositionSession::Axis::X, 0, 10, 0));
  assert(session.arm(17, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.waiting_for_block());
  assert(session.task_id() == 17 && session.point_id() == 2);
  assert(!session.bind(first, FlyPositionSession::Axis::Y, 0, 10, false));
  assert(session.failed());
  assert(!session.arm(18, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  session.cancel();

  // 跨段或其他轴同时移动均拒绝；不把分段轨迹误认为声明的整段。
  assert(session.arm(17, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(!session.bind(first, FlyPositionSession::Axis::X, 0, 5, false));
  assert(session.failed());
  session.cancel();
  assert(session.arm(17, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(!session.bind(first, FlyPositionSession::Axis::X, 0, 10, true));
  assert(session.failed());
  session.cancel();

  // 合法正向任务最多产生一条事件；事件取出后运动结束前仍不能复用。
  assert(session.arm(17, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(session.active_block());
  assert(!session.observe(first, 4));
  assert(session.observe(first, 6));
  assert(session.take(event));
  assert(event.task_id == 17 && event.point_id == 2 && event.step == 6 && event.axis == FlyPositionSession::Axis::X);
  assert(!session.take(event));
  assert(!session.arm(18, 2, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(!session.observe(first, 10));
  assert(session.end_block(first, 10));
  assert(session.finish());

  // 反向跨点后先结束运动再读取事件，仍只允许消费一次。
  assert(session.arm(18, 3, FlyPositionSession::Axis::Y, 10, 0, 5));
  assert(session.axis() == FlyPositionSession::Axis::Y);
  assert(session.bind(first, FlyPositionSession::Axis::Y, 10, 0, false));
  assert(session.observe(first, 5));
  assert(!session.observe(first, 0));
  assert(session.end_block(first, 0));
  assert(session.take(event));
  assert(event.axis == FlyPositionSession::Axis::Y && event.step == 5);
  assert(session.complete());
  assert(session.finish());
  assert(!session.waiting_for_block() && session.task_id() == 0);

  // 块身份变化、跨点后反向、缺少目标和取消后的迟到事件均不能成功。
  assert(session.arm(19, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(!session.observe(other, 5));
  assert(session.failed());
  session.cancel();
  assert(session.arm(20, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(session.observe(first, 6));
  assert(!session.observe(first, 4));
  assert(session.failed());
  assert(!session.take(event));
  session.cancel();
  // 未结束的任务遇到第二个规划块时必须失效，不能继续发送已登记事件。
  assert(session.arm(23, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(session.observe(first, 5));
  assert(!session.bind(other, FlyPositionSession::Axis::X, 10, 20, false));
  assert(session.failed());
  assert(!session.take(event));
  session.cancel();
  // ISR 发现不支持的运动类型时可主动失效，不得发送先前事件。
  assert(session.arm(24, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(session.observe(first, 5));
  session.invalidate();
  assert(session.failed() && !session.active_block());
  assert(!session.take(event));
  session.cancel();
  assert(session.arm(21, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(!session.end_block(first, 10));
  assert(session.failed());
  session.cancel();
  assert(session.arm(22, 1, FlyPositionSession::Axis::X, 0, 10, 5));
  assert(session.bind(first, FlyPositionSession::Axis::X, 0, 10, false));
  assert(session.observe(first, 5));
  session.cancel();
  assert(!session.take(event));
  assert(!session.observe(first, 6));
  return 0;
}
