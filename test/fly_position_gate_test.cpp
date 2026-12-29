// 独立验证跨点状态机；该测试不模拟中断同步或真实运动。
#include "../Marlin/src/feature/fly_position_gate.h"
#include <cassert>
#include <cstdint>

int main() {
  // gate 是测试用的独立单次事件状态机，event 接收已登记的事件。
  FlyPositionGate gate;
  FlyPositionGate::Event event{};

  // 零任务号、静止段、起点及路径外目标均不得装载。
  assert(!gate.arm(0, 1, 0, 10, 5));
  assert(!gate.arm(1, 1, 0, 0, 0));
  assert(!gate.arm(1, 1, 0, 10, 0));
  assert(!gate.arm(1, 1, 0, 10, 11));
  assert(!gate.arm(1, 1, 10, 0, 10));
  assert(!gate.arm(1, 1, 10, 0, -1));

  // 正向跨点只产生一个事件，未消费时不能覆盖或重复登记。
  assert(gate.arm(11, 7, 0, 10, 5));
  assert(!gate.arm(12, 8, 0, 10, 5));
  assert(!gate.observe(4));
  assert(gate.observe(6));
  assert(!gate.observe(7));
  assert(!gate.arm(12, 8, 0, 10, 5));
  assert(gate.take(event));
  assert(event.task_id == 11 && event.point_id == 7 && event.step == 6);
  assert(!gate.take(event));

  // 反向运动允许在终点触发，不做有符号减法以避免极值溢出。
  assert(gate.arm(13, 9, INT32_MAX, INT32_MIN, INT32_MIN));
  assert(!gate.observe(0));
  assert(gate.observe(INT32_MIN));
  assert(gate.take(event));
  assert(event.task_id == 13 && event.step == INT32_MIN);

  // 反向回退和超出声明终点均使任务无效，直到取消才能重用。
  assert(gate.arm(14, 1, 0, 10, 5));
  assert(!gate.observe(3));
  assert(!gate.observe(2));
  assert(gate.invalid());
  assert(!gate.observe(5));
  assert(!gate.arm(15, 1, 0, 10, 5));
  gate.cancel();
  assert(gate.arm(15, 1, 0, 10, 5));
  assert(!gate.observe(11));
  assert(gate.invalid());
  gate.cancel();
  assert(gate.arm(18, 1, 10, 0, 5));
  assert(!gate.observe(7));
  assert(!gate.observe(8));
  assert(gate.invalid());
  gate.cancel();
  assert(gate.arm(19, 1, 10, 0, 5));
  assert(!gate.observe(-1));
  assert(gate.invalid());
  gate.cancel();

  // 取消待发事件及等待中的任务都不能留下迟到结果。
  assert(gate.arm(16, 2, 10, 0, 5));
  assert(gate.observe(5));
  gate.cancel();
  assert(!gate.take(event));
  assert(gate.arm(17, 2, 10, 0, 5));
  gate.cancel();
  assert(!gate.observe(5));
  assert(!gate.take(event));
  return 0;
}
