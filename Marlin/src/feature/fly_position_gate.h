/**
 * 飞拍位置事件的单次跨点判定原型。
 *
 * 本文件尚未接入步进中断、G-code 或串口，不提供可用的固件功能。
 * 调用方必须串行化所有访问，并在装载、取消、复位和取出事件时
 * 保护与步进中断共享的数据；本类本身不提供中断同步。
 */
#pragma once

#include <stdint.h>

/** 仅处理调用方已经确认的单轴、单段指令步数运动。 */
class FlyPositionGate {
public:
  /** 事件记录中的任务号、点位号和指令步数，不代表编码器位置。 */
  struct Event {
    /// 本次过镜的非零任务号，由调用方保证在会话内不复用。
    uint32_t task_id;
    /// 本次过镜中的点位编号，由调用方定义。
    uint32_t point_id;
    /// 事件发生时的轴指令步数，并非实际物理位置。
    int32_t step;
  };

  /**
   * 装载一个目标；起点不触发，终点允许触发。
   * start、end 和 target 均为同一轴的指令步数，调用方负责核验
   * 坐标变换、路径、运动方向及实际执行块与该段一致。
   * 已装载或有未取出的事件时拒绝覆盖，返回是否成功。
   */
  bool arm(const uint32_t task_id, const uint32_t point_id,
           const int32_t start, const int32_t end, const int32_t target) {
    // 只有空闲状态且目标位于有方向的区间内时才允许装载。
    if (state_ != State::idle || !task_id || start == end
        || (end > start ? target <= start || target > end
                        : target >= start || target < end)) return false;
    task_id_ = task_id;
    point_id_ = point_id;
    target_ = target;
    last_ = start;
    end_ = end;
    forward_ = end > start;
    state_ = State::armed;
    return true;
  }

  /**
   * 根据同一执行段的最新轴指令步数检查跨点。
   * 返回 true 表示本次登记了事件；反向或越过终点时使任务失效，
   * 调用方须另行报告运动失败，不能将 false 当作成功。
   */
  bool observe(const int32_t step) {
    if (state_ != State::armed) return false;
    // 任何反向或越界更新都不允许生成事件。
    if (forward_ ? step < last_ || step > end_ : step > last_ || step < end_) {
      state_ = State::invalid;
      return false;
    }
    last_ = step;
    // 一次更新可能跨过多个步数，仍只登记一次。
    if (forward_ ? step >= target_ : step <= target_) {
      event_.task_id = task_id_;
      event_.point_id = point_id_;
      event_.step = step;
      state_ = State::pending;
      return true;
    }
    return false;
  }

  /** 仅取出一次已登记事件；out 为输出参数，失败时不修改。 */
  bool take(Event &out) {
    if (state_ != State::pending) return false;
    out = event_;
    state_ = State::idle;
    return true;
  }

  /** 停止、断连或任务失败时丢弃未发送事件和待触发任务。 */
  void cancel() { state_ = State::idle; }

  /** 返回步数更新是否出现反向或越过声明的运动终点。 */
  bool invalid() const { return state_ == State::invalid; }

private:
  // 状态表示空闲、等待跨点、待取出事件或无效运动。
  enum class State : uint8_t { idle, armed, pending, invalid };
  // 当前状态受调用方的中断同步保护。
  State state_ = State::idle;
  // 当前过镜的任务号，零不允许装载。
  uint32_t task_id_ = 0;
  // 当前过镜的点位编号。
  uint32_t point_id_ = 0;
  // 目标位置、最近观测位置和段终点，单位均为轴指令步数。
  int32_t target_ = 0, last_ = 0, end_ = 0;
  // true 表示该段沿轴正方向执行。
  bool forward_ = false;
  // 单槽事件；未取出时禁止覆盖，不使用动态内存。
  Event event_{};
};
