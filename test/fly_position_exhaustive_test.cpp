// 在有限步数范围内穷举双轴双方向的单步事件和任务收尾。
#include "../Marlin/src/feature/fly_position_adapter.h"
#include <cassert>

int main() {
  // adapter 是独立事件状态，task 为同一固件启动周期内递增的任务号。
  FlyPositionAdapter adapter;
  uint32_t task = 0;
  // axis 为 X/Y 协议编号，start/end 为该轴的模拟起终点步数。
  for (uint8_t axis = 0; axis < 2; ++axis)
    for (int32_t start = -4; start <= 4; ++start)
      for (int32_t end = -4; end <= 4; ++end) {
        if (start == end) continue;
        // direction 是路径的单步方向，target 依次覆盖起点开、终点闭区间。
        const int32_t direction = end > start ? 1 : -1;
        for (int32_t target = start + direction; direction > 0 ? target <= end : target >= end; target += direction) {
          // command 描述一次单轴任务，block 为该轮唯一模拟块身份。
          FlyPositionCommand command{};
          command.kind = FlyPositionCommand::Kind::arm;
          command.task_id = ++task;
          command.point_id = 3;
          command.axis = axis;
          command.start = start;
          command.end = end;
          command.target = target;
          // block 为该轮唯一模拟块身份，不访问实际地址。
          const uintptr_t block = uintptr_t(task);
          assert(adapter.execute(command, true, axis == 0 ? start : 0, axis == 1 ? start : 0, 0));
          assert(adapter.begin_block(block, axis == 0 ? start : 0, axis == 1 ? start : 0,
                                     axis == 0 ? end - start : 0, axis == 1 ? end - start : 0, false));
          // step 是该轴的逐次指令步数，event 和 count 验证只在目标处发出一次。
          FlyPositionSession::Event event{};
          int count = 0;
          // step 依次遍历路径上的每个指令步数。
          for (int32_t step = start + direction; direction > 0 ? step <= end : step >= end; step += direction) {
            assert(adapter.step(block, axis == 0 ? step : 0, axis == 1 ? step : 0));
            if (adapter.take(event)) {
              ++count;
              assert(event.task_id == task && event.point_id == 3 && event.step == target && step == target);
            }
          }
          assert(count == 1);
          assert(adapter.end_block(block, axis == 0 ? end : 0, axis == 1 ? end : 0));
          assert(adapter.finish());
          assert(!adapter.take(event));
        }
      }
  // 两轴、全部正反方向及区间内目标共覆盖 480 条路径。
  assert(task == 480);
  return 0;
}
