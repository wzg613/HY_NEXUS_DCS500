#ifndef NEXUS_CTRL_BUS_DIAGNOSTICS_H
#define NEXUS_CTRL_BUS_DIAGNOSTICS_H

// B 方案（DCS-lite）M4-2：总线状态 → 点位质量/原因码。
//
// 目标：把“链路断了/读失败/写失败/重连中”变成上位机可解释的
// Quality + Reason，而不是只留一个计数器。映射口径：
//   · Up 且本拍无错        -> Good / None
//   · Connecting / Down    -> Bad  / NotConnected
//   · Reconnecting         -> Bad  / CommError
//   · Up 但读失败          -> Bad  / CommError（调用方保留上一帧值）
//   · Up 但写失败          -> Bad  / CommError
//
// 注意：Bad + 保留上一帧值是 M1 契约允许的行为（Latch 失败时调用方保留旧帧），
// 但质量必须翻 Bad，不能让上位机把旧值当新值。

#include "io_bus.h"
#include "io_image.h"

#include <cstddef>
#include <cstdint>

namespace nexus {
namespace ctrl {

BusFault FaultFor(BusState state, bool readFailed, bool writeFailed) noexcept;

// 把一帧条目统一标成某个原因（保留 value/tagId/type，只改质量与原因）。
void MarkFault(IoEntry* entries, std::size_t count, Reason reason) noexcept;

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_BUS_DIAGNOSTICS_H
