// 独立验证实验性 M799 命令语法，未接入真实串口或运动。
#include "../Marlin/src/feature/fly_position_command.h"
#include <cassert>
#include <cstdint>

int main() {
  // command 保存完整解析结果，失败时调用方原值必须保持不变。
  FlyPositionCommand command{};
  assert(FlyPositionCommand::parse("M799 T17 P2 A0 S-100 E100 C0", command));
  assert(command.kind == FlyPositionCommand::Kind::arm);
  assert(command.task_id == 17 && command.point_id == 2 && command.axis == 0);
  assert(command.start == -100 && command.end == 100 && command.target == 0);
  assert(FlyPositionCommand::parse("M799 T4294967295 P0 A1 S2147483647 E-2147483648 C-1", command));
  assert(command.task_id == UINT32_MAX && command.start == INT32_MAX && command.end == INT32_MIN);
  assert(FlyPositionCommand::parse("M799 Q1", command));
  assert(command.kind == FlyPositionCommand::Kind::cancel);

  // invalid 依次覆盖缺项、重复项、错误轴、负任务号、溢出和非整数。
  const char *invalid[] = {
    "M799", "M799 Q0", "M799 Q1 T1", "M799 T0 P0 A0 S0 E10 C5",
    "M799 T-1 P0 A0 S0 E10 C5", "M799 T4294967296 P0 A0 S0 E10 C5",
    "M799 T1 P0 A2 S0 E10 C5", "M799 T1 P0 A0 S0 E10 C2147483648",
    "M799 T1 P0 A0 S-2147483649 E10 C5", "M799 T1 P0 A0 S0.5 E10 C5",
    "M799 T1 P0 A0 S0 E10 C5 T2", "M799 T1 P0 A0 S0 E10 C5 ok",
    "M799 T1P0 A0 S0 E10 C5", "M799 T+1 P0 A0 S0 E10 C5"
  };
  // line 是当前无效命令；解析失败不能改写已有输出。
  for (const char *line : invalid) {
    command.task_id = 123;
    assert(!FlyPositionCommand::parse(line, command));
    assert(command.task_id == 123);
  }
  return 0;
}
