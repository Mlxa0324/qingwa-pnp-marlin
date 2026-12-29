/** 默认关闭的飞拍位置事件固件接口；中断侧仅记录状态。 */
#pragma once
#include "../inc/MarlinConfig.h"

#if ENABLED(IVY_FLY_POSITION_EVENT)
  #include "fly_position_command.h"
  #include "../module/planner.h"

  namespace IvyFly {
    /** command 是已校验的装载或取消请求。 */
    bool execute(const FlyPositionCommand &command);
    /** block 是即将执行的运动块，x/y 为起点指令步数；仅供步进中断调用。 */
    bool begin_block(block_t *block, int32_t x, int32_t y);
    /** 检查同步块是否与飞拍任务冲突；仅供步进中断调用。 */
    bool sync_block();
    /** block 是执行块，x/y 为本次步进后指令步数；仅供步进中断调用。 */
    bool step(block_t *block, int32_t x, int32_t y);
    /** block 是结束块，x/y 为终点指令步数；仅供步进中断调用。 */
    bool end_block(block_t *block, int32_t x, int32_t y);
    /** 返回锁存错误；仅供步进中断调用。 */
    bool failed();
    /** 运动块被中止时撤销任务；仅供步进中断调用。 */
    void invalidate();
    /** 规划队列停止后取消任务，丢弃未发送事件。 */
    void cancel();
    /** 在常规上下文报告事件和处理故障，不得由中断调用。 */
    void poll();
  }
#endif
