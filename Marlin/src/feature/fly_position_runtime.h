/** 飞拍任务命令和运动块协调器；调用方负责中断同步及固件接入。 */
#pragma once
#include "fly_position_command.h"
#include "fly_position_session.h"

/** 不持有硬件资源的单槽任务协调器。 */
class FlyPositionRuntime {
public:
  /** 任务失败来源，供主循环发送诊断。 */
  enum class Fault : uint8_t {
    none,    // 没有等待报告的错误。
    invalid, // 运动块、位置或方向不匹配。
    timeout  // 任务装载后未及时开始运动。
  };
  /** command 是已解析请求；idle 为规划器空闲状态，x/y 是指令步数，now_ms 为单调毫秒。 */
  bool execute(const FlyPositionCommand &command, const bool idle, const int32_t x, const int32_t y, const uint32_t now_ms) {
    if (command.kind == FlyPositionCommand::Kind::cancel) {
      cancel();
      return true;
    }
    // 在接受新任务前检查旧任务是否因长时间未进入运动块而失效。
    expire(now_ms);
    if (!idle || !command.task_id || command.task_id <= last_task_id_ || command.axis > 1) return false;
    // axis 是协议指定的水平轴，actual_start 是该轴当前指令步数。
    const FlyPositionSession::Axis axis = command.axis == 0 ? FlyPositionSession::Axis::X : FlyPositionSession::Axis::Y;
    const int32_t actual_start = command.axis == 0 ? x : y;
    if (actual_start != command.start
        || !session_.arm(command.task_id, command.point_id, axis, command.start, command.end, command.target)) return false;
    last_task_id_ = command.task_id;
    armed_at_ms_ = now_ms;
    return true;
  }
  /** 返回是否正在等待唯一运动块。 */
  bool waiting_for_block() const { return session_.waiting_for_block(); }
  /** block 为执行块身份，其余字段为该单轴块的实际元数据。 */
  bool bind(const uintptr_t block, const FlyPositionSession::Axis axis, const int32_t start, const int32_t end, const bool other_axes) {
    // result 表示当前块是否与装载的单轴路径一致。
    const bool result = session_.bind(block, axis, start, end, other_axes);
    record_invalid();
    return result;
  }
  /** block 为执行块身份，step 为最新轴指令步数。 */
  bool observe(const uintptr_t block, const int32_t step) {
    // result 仅在本次观测首次跨点时为真。
    const bool result = session_.observe(block, step);
    record_invalid();
    return result;
  }
  /** block 为执行块身份，step 为最终轴指令步数。 */
  bool end_block(const uintptr_t block, const int32_t step) {
    // result 表示运动块及终点是否完成核验。
    const bool result = session_.end_block(block, step);
    record_invalid();
    return result;
  }
  /** out 用于接收尚未发送的事件。 */
  bool take(FlyPositionSession::Event &out) { return session_.take(out); }
  /** 事件已取出且运动块结束时释放任务槽。 */
  bool finish() { return session_.finish(); }

  /** 返回当前绑定的轴；仅在任务活动期间使用。 */
  FlyPositionSession::Axis axis() const { return session_.axis(); }

  /** 返回是否正在执行已绑定块。 */
  bool active_block() const { return session_.active_block(); }

  /** 返回任务是否已完成且事件已取出。 */
  bool complete() const { return session_.complete(); }

  /** 返回是否发生必须停止运动的协议或块错误。 */
  bool failed() const { return session_.failed(); }

  /** 返回当前锁存的失败原因。 */
  Fault fault() const { return fault_; }

  /** 返回当前任务号，供错误报告使用。 */
  uint32_t task_id() const { return session_.task_id(); }

  /** 返回当前点位号，供错误报告使用。 */
  uint32_t point_id() const { return session_.point_id(); }

  /** 对不支持的运动锁存失败，不直接操作硬件。 */
  void invalidate() { session_.invalidate(); record_invalid(); }

  /** 停止或连接清理时丢弃活动任务。 */
  void cancel() { session_.cancel(); fault_ = Fault::none; }

  /** now_ms 是回绕的单调毫秒；装载后长时间没有运动块时失效。 */
  bool expire(const uint32_t now_ms) {
    if (!session_.waiting_for_block() || uint32_t(now_ms - armed_at_ms_) < ARM_TIMEOUT_MS) return false;
    session_.invalidate();
    fault_ = Fault::timeout;
    return true;
  }

private:
  // session_ 维护唯一运动块、跨点事件和消费状态。
  FlyPositionSession session_;
  // last_task_id_ 防止固件运行期间复用已接受任务号；复位后重新开始。
  uint32_t last_task_id_ = 0;
  // armed_at_ms_ 是任务装载时的回绕单调毫秒。
  uint32_t armed_at_ms_ = 0;
  // fault_ 保存失败原因，直到停止或取消清理。
  Fault fault_ = Fault::none;
  // ARM_TIMEOUT_MS 限制装载后等待运动块的时长，单位毫秒。
  static constexpr uint32_t ARM_TIMEOUT_MS = 5000;

  // 任务状态失效时保留第一条失败原因，供主循环报告。
  void record_invalid() {
    if (session_.failed() && fault_ == Fault::none) fault_ = Fault::invalid;
  }
};
