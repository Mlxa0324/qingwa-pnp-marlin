/** 将有限的单轴运动块转换为飞拍任务状态；调用方负责中断同步。 */
#pragma once
#include "fly_position_runtime.h"
#include <limits.h>

/** 中断侧不执行串口输出、动态分配或等待。 */
class FlyPositionAdapter {
public:
  /** command 为解析后的命令，idle 为规划器空闲状态，x/y 为当前步数，now_ms 为单调毫秒。 */
  bool execute(const FlyPositionCommand &command, const bool idle, const int32_t x, const int32_t y, const uint32_t now_ms) {
    return runtime_.execute(command, idle, x, y, now_ms);
  }

  /** block 为块身份；x/y 为起点步数，dx/dy 为有符号步数增量，other_axes 标记其他轴运动。 */
  bool begin_block(const uintptr_t block, const int32_t x, const int32_t y,
                   const int64_t dx, const int64_t dy, const bool other_axes) {
    if (runtime_.failed()) return false;
    if (runtime_.complete()) {
      // 主循环确认规划队列空闲前，额外块必须视为跨段错误。
      runtime_.invalidate();
      return false;
    }
    if (!runtime_.waiting_for_block() && !runtime_.active_block()) return true;
    // axis 是任务轴，start/end 是该轴实际块端点；使用 64 位中间值检测溢出。
    const FlyPositionSession::Axis axis = runtime_.axis();
    const int32_t start = axis == FlyPositionSession::Axis::X ? x : y;
    const int64_t end = int64_t(start) + (axis == FlyPositionSession::Axis::X ? dx : dy);
    if (end < INT32_MIN || end > INT32_MAX) {
      runtime_.invalidate();
      return false;
    }
    // unexpected 表示存在除任务轴之外的运动，必须拒绝整个任务。
    const bool unexpected = other_axes || (axis == FlyPositionSession::Axis::X ? dy != 0 : dx != 0);
    return runtime_.bind(block, axis, start, int32_t(end), unexpected);
  }

  /** 任务活动时不接受同步块；其位置变更无法视作过镜运动。 */
  bool sync_block() {
    if (runtime_.failed()) return false;
    if (runtime_.complete()) {
      runtime_.invalidate();
      return false;
    }
    if (runtime_.waiting_for_block() || runtime_.active_block()) {
      runtime_.invalidate();
      return false;
    }
    return true;
  }

  /** block 为执行块身份，x/y 为该次步进后的指令位置。 */
  bool step(const uintptr_t block, const int32_t x, const int32_t y) {
    if (runtime_.failed()) return false;
    if (!runtime_.active_block()) return true;
    runtime_.observe(block, runtime_.axis() == FlyPositionSession::Axis::X ? x : y);
    return !runtime_.failed();
  }

  /** block 为结束块身份，x/y 为最终指令步数。 */
  bool end_block(const uintptr_t block, const int32_t x, const int32_t y) {
    if (runtime_.failed()) return false;
    if (!runtime_.active_block()) return true;
    return runtime_.end_block(block, runtime_.axis() == FlyPositionSession::Axis::X ? x : y);
  }

  /** out 为跨点事件输出；调用方须在主循环中发送。 */
  bool take(FlyPositionSession::Event &out) { return runtime_.take(out); }
  /** 事件已取出且块结束时释放任务。 */
  bool finish() { return runtime_.finish(); }
  /** 返回任务是否失败，失败时必须先停止队列。 */
  bool failed() const { return runtime_.failed(); }
  /** 返回锁存的失败类型。 */
  FlyPositionRuntime::Fault fault() const { return runtime_.fault(); }
  /** 返回当前任务编号。 */
  uint32_t task_id() const { return runtime_.task_id(); }
  /** 返回当前点位编号。 */
  uint32_t point_id() const { return runtime_.point_id(); }
  /** now_ms 是回绕单调毫秒。 */
  bool expire(const uint32_t now_ms) { return runtime_.expire(now_ms); }
  /** 停止时清空任务与事件。 */
  void cancel() { runtime_.cancel(); }
  /** 运动块被外部中止时锁存失败。 */
  void invalidate() { runtime_.invalidate(); }

private:
  // runtime_ 保存唯一任务、跨点事件及锁存错误。
  FlyPositionRuntime runtime_;
};
