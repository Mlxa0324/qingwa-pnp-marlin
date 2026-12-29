/** M799 为默认关闭的实验性飞拍位置事件装载命令。 */
#include "../../inc/MarlinConfig.h"
#if ENABLED(IVY_FLY_POSITION_EVENT)
  #include "../gcode.h"
  #include "../../feature/fly_position_firmware.h"

  void GcodeSuite::M799() {
    // command 保存完整解析结果；非法输入不会进入运动状态机。
    FlyPositionCommand command{};
    if (!FlyPositionCommand::parse(parser.command_ptr, command) || !IvyFly::execute(command))
      SERIAL_ERROR_MSG("IVY_FLY_INVALID");
  }
#endif
