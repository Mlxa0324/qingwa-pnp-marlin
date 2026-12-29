/** 实验性位置事件：中断登记，常规上下文处理串口与停止。 */
#include "fly_position_firmware.h"

#if ENABLED(IVY_FLY_POSITION_EVENT)
  #if !MB(OPULO_LUMEN_REV5) || !IS_FULL_CARTESIAN || ANY(INPUT_SHAPING_X, INPUT_SHAPING_Y, DIRECT_STEPPING, FT_MOTION, MARKFORGED_XY, MARKFORGED_YX, BABYSTEPPING)
    #error "IVY_FLY_POSITION_EVENT 仅支持未启用特殊运动功能的 REV5 笛卡尔配置"
  #endif

  #include "fly_position_adapter.h"
  #include "../module/stepper.h"
  #include "../core/serial.h"

  // adapter 保存任务状态；主循环访问时禁止步进中断并发修改。
  static FlyPositionAdapter adapter;

  bool IvyFly::execute(const FlyPositionCommand &command) {
    // idle、x、y 和 now 分别为规划器状态、两轴指令步数和当前单调毫秒。
    const bool idle = !planner.busy();
    const int32_t x = stepper.position(X_AXIS), y = stepper.position(Y_AXIS);
    const uint32_t now = millis();
    // accepted 表示命令通过状态与起点检查。
    bool accepted;
    CRITICAL_SECTION_START();
    accepted = adapter.execute(command, idle, x, y, now);
    CRITICAL_SECTION_END();
    return accepted;
  }

  bool IvyFly::begin_block(block_t *block, const int32_t x, const int32_t y) {
    // dx/dy 是块的有符号步数增量，宽整数避免大步数计算溢出。
    const int64_t dx = TEST(block->direction_bits, X_AXIS) ? -int64_t(block->steps.x) : int64_t(block->steps.x);
    const int64_t dy = TEST(block->direction_bits, Y_AXIS) ? -int64_t(block->steps.y) : int64_t(block->steps.y);
    // other 标记 Z、挤出机和额外轴是否参与运动。
    bool other = false;
    // axis 依次遍历规划块中的逻辑轴索引。
    LOOP_LOGICAL_AXES(axis) if (axis != X_AXIS && axis != Y_AXIS && block->steps[axis]) other = true;
    return adapter.begin_block(uintptr_t(block), x, y, dx, dy, other);
  }
  bool IvyFly::sync_block() { return adapter.sync_block(); }
  bool IvyFly::step(block_t *block, const int32_t x, const int32_t y) { return adapter.step(uintptr_t(block), x, y); }
  bool IvyFly::end_block(block_t *block, const int32_t x, const int32_t y) { return adapter.end_block(uintptr_t(block), x, y); }
  bool IvyFly::failed() { return adapter.failed(); }
  void IvyFly::invalidate() { adapter.invalidate(); }

  void IvyFly::cancel() {
    CRITICAL_SECTION_START();
    adapter.cancel();
    CRITICAL_SECTION_END();
  }

  void IvyFly::poll() {
    // now 为当前单调毫秒，event 用于复制待发送事件，fault 和任务标识用于故障上报。
    const uint32_t now = millis();
    FlyPositionSession::Event event{};
    FlyPositionRuntime::Fault fault;
    uint32_t task, point;
    bool has_event;
    CRITICAL_SECTION_START();
    adapter.expire(now);
    fault = adapter.fault();
    task = adapter.task_id();
    point = adapter.point_id();
    has_event = fault == FlyPositionRuntime::Fault::none && adapter.take(event);
    // 只有规划队列真正空闲时才释放任务，防止已排队的第二段漏过检查。
    if (fault == FlyPositionRuntime::Fault::none && !planner.busy()) adapter.finish();
    CRITICAL_SECTION_END();
    if (fault != FlyPositionRuntime::Fault::none) {
      // 故障期间中断保持不发脉冲；先清空运动队列，再在普通上下文上报。
      planner.quick_stop();
      if (fault == FlyPositionRuntime::Fault::timeout)
        SERIAL_ECHO_MSG("IVY_FLY_ERROR V1 T", task, " P", point, " Rtimeout");
      else
        SERIAL_ECHO_MSG("IVY_FLY_ERROR V1 T", task, " P", point, " Rinvalid");
    }
    else if (has_event) {
      // axis 是协议要求的大写轴字母，step 为跨点时指令步数。
      const char axis = event.axis == FlyPositionSession::Axis::X ? 'X' : 'Y';
      SERIAL_ECHO_MSG("IVY_FLY_EVENT V1 T", event.task_id, " P", event.point_id, " A", AS_CHAR(axis), " S", event.step);
    }
  }
#endif
