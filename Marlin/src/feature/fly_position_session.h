/** 飞拍任务与单段运动的绑定原型；尚未接入固件或中断。 */
#pragma once
#include <stdint.h>
#include "fly_position_gate.h"

/** 调用方必须自行同步中断和普通线程访问。 */
class FlyPositionSession {
public:
  /** 支持的单轴过镜方向。 */
  enum class Axis : uint8_t {
    /// X 轴单段过镜。
    X,
    /// Y 轴单段过镜。
    Y
  };
  /** 事件标识与实际观测的指令步数。 */
  struct Event {
    /// 非零任务编号。
    uint32_t task_id;
    /// 任务内点位编号。
    uint32_t point_id;
    /// 事件对应水平轴。
    Axis axis;
    /// 事件发生时的轴指令步数。
    int32_t step;
  };
  /**
   * 装载一次单轴任务。task_id 不可为零；start/end/target 为指令步数。
   * 目标必须位于起点开、终点闭区间；活动任务不能被覆盖。
   */
  bool arm(const uint32_t task_id, const uint32_t point_id, const Axis axis,
           const int32_t start, const int32_t end, const int32_t target) {
    if (state_ != State::idle || (axis != Axis::X && axis != Axis::Y)) return false;
    if (!gate_.arm(task_id, point_id, start, end, target)) return false;
    task_id_ = task_id;
    point_id_ = point_id;
    axis_ = axis;
    start_ = last_ = start;
    end_ = end;
    forward_ = end > start;
    block_done_ = false;
    state_ = State::armed;
    return true;
  }

  /**
   * 将任务绑定到唯一执行块。block 是非零块身份，start/end 为该块的轴步数端点；
   * other_axes 为真表示其他轴也移动，必须拒绝。块不匹配时锁存失败。
   */
  bool bind(const uintptr_t block, const Axis axis, const int32_t start,
            const int32_t end, const bool other_axes) {
    if (state_ != State::armed) {
      // 活动任务遇到额外规划块时锁存错误并丢弃待发事件。
      if (state_ != State::idle && state_ != State::failed) fail();
      return false;
    }
    if (!block || axis != axis_ || start != start_ || end != end_ || other_axes) {
      fail();
      return false;
    }
    block_ = block;
    state_ = State::running;
    return true;
  }

  /**
   * block 为当前执行块身份，step 为最新指令步数；仅首次跨点返回 true。
   * 即使事件已取出，也继续检查本块是否发生逆向、越界或身份变化。
   */
  bool observe(const uintptr_t block, const int32_t step) {
    if (state_ != State::running && state_ != State::pending && state_ != State::reported) return false;
    if (block_done_ || block != block_
        || (forward_ ? step < last_ || step > end_ : step > last_ || step < end_)) {
      fail();
      return false;
    }
    last_ = step;
    if (state_ == State::running && gate_.observe(step)) {
      state_ = State::pending;
      return true;
    }
    if (gate_.invalid()) fail();
    return false;
  }

  /**
   * block 和 step 为结束块身份及最终轴步数。事件尚未产生或终点不匹配时失败；
   * 事件尚未取出时允许在块结束后取出，但不能装载新任务。
   */
  bool end_block(const uintptr_t block, const int32_t step) {
    if (state_ != State::running && state_ != State::pending && state_ != State::reported) return false;
    if (block_done_ || block != block_ || step != end_ || step != last_ || state_ == State::running) {
      fail();
      return false;
    }
    block_done_ = true;
    if (state_ == State::reported) state_ = State::completed;
    return true;
  }

  /** 只取出一次当前事件；out 是输出参数，失败时不修改。 */
  bool take(Event &out) {
    if (state_ != State::pending) return false;
    // event 是底层跨点记录，读取成功后才写入调用方输出。
    FlyPositionGate::Event event{};
    if (!gate_.take(event)) {
      fail();
      return false;
    }
    out.task_id = event.task_id;
    out.point_id = event.point_id;
    out.axis = axis_;
    out.step = event.step;
    state_ = block_done_ ? State::completed : State::reported;
    return true;
  }

  /** 事件已消费且块已结束后，显式释放任务槽。 */
  bool finish() {
    if (state_ != State::completed) return false;
    cancel();
    return true;
  }

  /** 返回当前任务是否因块或位置异常而失效。 */
  bool failed() const { return state_ == State::failed; }

  /** 返回是否已装载且等待第一个运动块。 */
  bool waiting_for_block() const { return state_ == State::armed; }

  /** 返回当前已绑定的运动轴。 */
  Axis axis() const { return axis_; }

  /** 返回当前任务编号；空闲时为零。 */
  uint32_t task_id() const { return task_id_; }

  /** 返回当前任务的点位编号。 */
  uint32_t point_id() const { return point_id_; }

  /** 返回块结束且事件已取出的状态。 */
  bool complete() const { return state_ == State::completed; }

  /** 返回是否正在执行已绑定的唯一运动块。 */
  bool active_block() const { return state_ == State::running || state_ == State::pending || state_ == State::reported; }

  /** 对无法安全判定的运动锁存失败。 */
  void invalidate() {
    if (state_ != State::idle && state_ != State::failed) fail();
  }

  /** 停止或断连时清除任务及未发送事件。 */
  void cancel() {
    gate_.cancel();
    state_ = State::idle;
    task_id_ = point_id_ = 0;
    block_ = 0;
    block_done_ = false;
  }

private:
  // state_ 的状态为闲置、已装载、执行中、事件待取、已取出、已完成或失败。
  enum class State : uint8_t {
    idle,      // 没有活动任务。
    armed,     // 已装载，等待唯一运动块。
    running,   // 已绑定块，尚未跨过目标。
    pending,   // 已跨点，事件等待取出。
    reported,  // 事件已取出，运动块尚未完成。
    completed, // 事件已取出且运动块已完成。
    failed     // 跨段、方向或位置不匹配。
  };
  // gate_ 负责该轴一次性跨点判断；调用方必须保护中断并发访问。
  FlyPositionGate gate_;
  // state_ 是当前单槽任务阶段。
  State state_ = State::idle;
  // axis_ 是任务声明的唯一水平运动轴。
  Axis axis_ = Axis::X;
  // task_id_ 和 point_id_ 分别记录当前任务和点位编号。
  uint32_t task_id_ = 0, point_id_ = 0;
  // start_、end_、last_ 分别是块起点、终点和最近观测步数。
  int32_t start_ = 0, end_ = 0, last_ = 0;
  // block_ 是已绑定的非零执行块身份。
  uintptr_t block_ = 0;
  // forward_ 表示轴朝步数增加方向运动。
  bool forward_ = false;
  // block_done_ 标记块已经到达并核验终点。
  bool block_done_ = false;

  // 锁存失败并丢弃待发事件，直到调用方明确取消。
  void fail() {
    gate_.cancel();
    state_ = State::failed;
  }
};
