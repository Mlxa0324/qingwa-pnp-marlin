/** 实验性 M799 命令解析；尚未接入固件命令分发。 */
#pragma once
#include <stdint.h>
#include <string.h>

/** 仅用于单次跨点任务及显式取消的命令数据。 */
struct FlyPositionCommand {
  /** arm 装载单次任务；cancel 撤销当前任务。 */
  enum class Kind : uint8_t {
    arm,    // 装载一段单轴跨点任务。
    cancel  // 撤销当前任务及未发送事件。
  };
  /// 解析出的命令类型。
  Kind kind;
  /// 非零任务编号。
  uint32_t task_id;
  /// 任务内点位编号。
  uint32_t point_id;
  /// 过镜轴，0 为 X、1 为 Y。
  uint8_t axis;
  /// start、end 和 target 分别为起点、终点和事件点的指令步数。
  int32_t start, end, target;
  /**
   * line 为完整 M799 命令；成功才写入 out。
   * 装载格式为 T任务 P点位 A轴 S起点 E终点 C事件点，取消格式为 Q1。
   */
  static bool parse(const char *line, FlyPositionCommand &out) {
    if (!line || strncmp(line, "M799", 4)) return false;
    // cursor 指向命令号后的参数，parsed 仅在全部校验成功后写入输出。
    const char *cursor = line + 4;
    FlyPositionCommand parsed{};
    // probe 向前查看首个参数，不改变正式解析指针。
    const char *probe = cursor;
    if (!skip_space(probe)) return false;
    if (*probe == 'Q') {
      // cancel_value 必须严格等于 1，不允许附加其他参数。
      uint32_t cancel_value = 0;
      if (!read_unsigned(cursor, 'Q', cancel_value) || cancel_value != 1 || !at_end(cursor)) return false;
      parsed.kind = Kind::cancel;
      out = parsed;
      return true;
    }
    // axis_value 使用完整整数解析，确认范围后才转换为字节。
    uint32_t axis_value = 0;
    if (!read_unsigned(cursor, 'T', parsed.task_id) || !parsed.task_id
        || !read_unsigned(cursor, 'P', parsed.point_id)
        || !read_unsigned(cursor, 'A', axis_value) || axis_value > 1
        || !read_signed(cursor, 'S', parsed.start)
        || !read_signed(cursor, 'E', parsed.end)
        || !read_signed(cursor, 'C', parsed.target)
        || !at_end(cursor)) return false;
    parsed.axis = static_cast<uint8_t>(axis_value);
    parsed.kind = Kind::arm;
    out = parsed;
    return true;
  }

private:
  // cursor 为参数指针；至少消耗一个空格或制表符。
  static bool skip_space(const char *&cursor) {
    if (*cursor != ' ' && *cursor != '\t') return false;
    while (*cursor == ' ' || *cursor == '\t') ++cursor;
    return true;
  }

  // cursor 位于字段结束处；仅允许末尾空格或制表符。
  static bool at_end(const char *cursor) {
    while (*cursor == ' ' || *cursor == '\t') ++cursor;
    return !*cursor;
  }

  // cursor 指向字段前空格，label 为字段名，limit 为允许的最大整数。
  static bool read_magnitude(const char *&cursor, const char label, const uint32_t limit, uint32_t &out) {
    if (!skip_space(cursor) || *cursor++ != label || *cursor < '0' || *cursor > '9') return false;
    // value 累计十进制数；每次乘加前检查上限，避免无符号溢出。
    uint32_t value = 0;
    while (*cursor >= '0' && *cursor <= '9') {
      // digit 是当前十进制位，取值 0 至 9。
      const uint32_t digit = static_cast<uint32_t>(*cursor++ - '0');
      if (value > (limit - digit) / 10U) return false;
      value = value * 10U + digit;
    }
    if (*cursor && *cursor != ' ' && *cursor != '\t') return false;
    out = value;
    return true;
  }

  // cursor 指向字段前空格，label 为字段名，out 接收无符号结果。
  static bool read_unsigned(const char *&cursor, const char label, uint32_t &out) {
    return read_magnitude(cursor, label, UINT32_MAX, out);
  }

  // cursor 指向字段前空格，label 为字段名，out 接收有符号步数。
  static bool read_signed(const char *&cursor, const char label, int32_t &out) {
    if (!skip_space(cursor) || *cursor++ != label) return false;
    // negative 记录可选负号；显式正号和空数值均不接受。
    const bool negative = *cursor == '-';
    if (negative) ++cursor;
    if (*cursor < '0' || *cursor > '9') return false;
    // magnitude 为绝对值，limit 为该符号允许的最大绝对值。
    uint32_t magnitude = 0;
    const uint32_t limit = negative ? 2147483648UL : 2147483647UL;
    while (*cursor >= '0' && *cursor <= '9') {
      // digit 是当前待累加的十进制位。
      const uint32_t digit = static_cast<uint32_t>(*cursor++ - '0');
      if (magnitude > (limit - digit) / 10U) return false;
      magnitude = magnitude * 10U + digit;
    }
    if (*cursor && *cursor != ' ' && *cursor != '\t') return false;
    out = negative ? (magnitude == 2147483648UL ? INT32_MIN : -static_cast<int32_t>(magnitude))
                   : static_cast<int32_t>(magnitude);
    return true;
  }
};
