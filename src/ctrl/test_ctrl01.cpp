// B 方案 M1：IoImage 契约与并发用例。
//
// 这些用例钉住四件事（任何一条退化都必须红）：
//   1. 布局：IoEntry 恒为 32 B（报文/跨站传输/整块 memcpy 的前提）；
//   2. 语义：Latch 返回的帧必须完整（半帧 = 事故）；
//   3. 不阻塞：读侧慢时写侧丢帧并计数，不覆盖正在读的槽；
//   4. 零分配：稳态循环里没有任何堆分配。

#include "io_image.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace nexus {
namespace ctrl {
namespace {

TEST(Ctrl01, EntryLayoutIsStable) {
  EXPECT_EQ(sizeof(IoEntry), 32u);
  EXPECT_EQ(offsetof(IoEntry, tagId), 0u);
  EXPECT_EQ(offsetof(IoEntry, tsMonoMs), 8u);
  EXPECT_EQ(offsetof(IoEntry, tsEpochMs), 16u);
  EXPECT_EQ(offsetof(IoEntry, value), 24u);
  EXPECT_TRUE(std::is_trivially_copyable<IoEntry>::value);
}

TEST(Ctrl01, PublishLatchRoundTrip) {
  IoImage image;
  ASSERT_TRUE(image.Init(8));
  EXPECT_EQ(image.Capacity(), 8u);

  std::vector<IoEntry> frame;
  frame.push_back(MakeFloat(1, 12.5, 1000));
  frame.push_back(MakeInt(2, -7, 1000, Quality::Uncertain, Reason::Timeout));
  frame.push_back(MakeBool(3, true, 1000, Quality::Bad, Reason::CommError));

  ASSERT_TRUE(image.Publish(frame.data(), frame.size(), 1234));

  std::vector<IoEntry> out(8);
  std::size_t count = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(image.Latch(out.data(), out.size(), &count, &ts));
  EXPECT_EQ(count, 3u);
  EXPECT_EQ(ts, 1234);
  EXPECT_EQ(out[0].tagId, 1u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 12.5);
  EXPECT_EQ(out[1].value.i, -7);
  EXPECT_EQ(out[1].quality, Quality::Uncertain);
  EXPECT_EQ(out[1].reason, Reason::Timeout);
  EXPECT_EQ(out[2].type, PointType::Bool);
  EXPECT_EQ(out[2].value.i, 1);
  EXPECT_EQ(out[2].reason, Reason::CommError);
}

TEST(Ctrl01, LatchBeforeFirstPublishFails) {
  IoImage image;
  ASSERT_TRUE(image.Init(4));
  std::vector<IoEntry> out(4);
  std::size_t count = 123;
  std::int64_t ts = 0;
  EXPECT_FALSE(image.Latch(out.data(), out.size(), &count, &ts));
  EXPECT_EQ(image.GetStats().reads, 0u);
}

TEST(Ctrl01, OverCapacityFrameIsRejectedNotTruncated) {
  IoImage image;
  ASSERT_TRUE(image.Init(2));
  IoEntry entries[3] = {MakeInt(1, 1, 1), MakeInt(2, 2, 1), MakeInt(3, 3, 1)};
  EXPECT_FALSE(image.Publish(entries, 3, 1));
  EXPECT_EQ(image.GetStats().rejected, 1u);
  EXPECT_EQ(image.GetStats().published, 0u);
}

TEST(Ctrl01, LatchBufferTooSmallFails) {
  IoImage image;
  ASSERT_TRUE(image.Init(8));
  IoEntry entries[3] = {MakeInt(1, 1, 1), MakeInt(2, 2, 1), MakeInt(3, 3, 1)};
  ASSERT_TRUE(image.Publish(entries, 3, 1));
  IoEntry one[1];
  std::size_t count = 0;
  std::int64_t ts = 0;
  EXPECT_FALSE(image.Latch(one, 1, &count, &ts));
  EXPECT_EQ(image.GetStats().latchFailures, 1u);
  // 失败后槽位必须释放，后续读仍能成功（不能把槽锁死）。
  IoEntry out[8];
  ASSERT_TRUE(image.Latch(out, 8, &count, &ts));
  EXPECT_EQ(count, 3u);
}

TEST(Ctrl01, DropsFrameWhenAllSlotsBusyThenRecovers) {
  IoImage image;
  ASSERT_TRUE(image.Init(4));
  IoEntry entries[2] = {MakeInt(1, 1, 1), MakeInt(2, 2, 1)};
  // 三个槽：连发三帧都成功（读者还没读，旧槽仍是 Published）。
  ASSERT_TRUE(image.Publish(entries, 2, 1));
  ASSERT_TRUE(image.Publish(entries, 2, 2));
  ASSERT_TRUE(image.Publish(entries, 2, 3));
  EXPECT_FALSE(image.Publish(entries, 2, 4));  // 无 Free 槽 ⇒ 丢帧
  EXPECT_EQ(image.GetStats().dropped, 1u);

  IoEntry out[4];
  std::size_t count = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(image.Latch(out, 4, &count, &ts));
  EXPECT_EQ(ts, 3);  // 读到的是最新一帧
  ASSERT_TRUE(image.Publish(entries, 2, 5));  // 读走一槽后恢复
  EXPECT_EQ(image.GetStats().published, 4u);
}

TEST(Ctrl01, ConcurrentReaderNeverSeesTornFrame) {
  IoImage image;
  ASSERT_TRUE(image.Init(64));
  std::atomic<bool> stop{false};
  std::atomic<std::uint64_t> mismatches{0};
  std::atomic<std::uint64_t> framesRead{0};

  std::thread writer([&]() {
    std::vector<IoEntry> frame(48);
    std::uint64_t f = 1;
    while (!stop.load(std::memory_order_relaxed)) {
      // 不变量：同一帧内所有条目的 (value.i - tagId) 都等于 f * 100000。
      for (std::size_t i = 0; i < frame.size(); ++i) {
        frame[i] = MakeInt(static_cast<std::uint32_t>(i),
                           static_cast<std::int64_t>(f * 100000 + i), 1);
      }
      image.Publish(frame.data(), frame.size(), static_cast<std::int64_t>(f));
      ++f;
    }
  });

  std::vector<IoEntry> out(64);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
  while (std::chrono::steady_clock::now() < deadline) {
    std::size_t count = 0;
    std::int64_t ts = 0;
    if (!image.Latch(out.data(), out.size(), &count, &ts)) continue;
    framesRead.fetch_add(1, std::memory_order_relaxed);
    ASSERT_GT(count, 0u);
    const std::int64_t base =
        out[0].value.i - static_cast<std::int64_t>(out[0].tagId);
    for (std::size_t i = 1; i < count; ++i) {
      const std::int64_t delta =
          out[i].value.i - static_cast<std::int64_t>(out[i].tagId);
      if (delta != base) mismatches.fetch_add(1, std::memory_order_relaxed);
    }
    // 帧序号必须与 ts 一致（ts 在写侧同一次 Publish 里写入）：
    // base = f*100000 ⇒ base/100000 == ts。
    EXPECT_EQ(base % 100000, 0);
    EXPECT_EQ(base / 100000, ts);
  }
  stop.store(true);
  writer.join();

  EXPECT_EQ(mismatches.load(), 0u) << "读到撕裂帧：同一帧内条目来自不同版本";
  EXPECT_GT(framesRead.load(), 0u);
  const auto stats = image.GetStats();
  EXPECT_EQ(stats.rejected, 0u);
}

TEST(Ctrl01, HotPathDoesNotAllocate) {
  IoImage image;
  ASSERT_TRUE(image.Init(256));
  std::vector<IoEntry> frame(128);
  for (std::size_t i = 0; i < frame.size(); ++i) {
    frame[i] = MakeFloat(static_cast<std::uint32_t>(i), static_cast<double>(i), 1);
  }
  std::vector<IoEntry> out(256);

  // 预热：让 vector/gtest 的惰性分配发生在计数之前。
  for (int i = 0; i < 100; ++i) {
    image.Publish(frame.data(), frame.size(), i);
    std::size_t n = 0;
    std::int64_t ts = 0;
    image.Latch(out.data(), out.size(), &n, &ts);
  }

#if defined(__GLIBC__)
  struct mallinfo2 before = mallinfo2();
  for (int i = 0; i < 20000; ++i) {
    ASSERT_TRUE(image.Publish(frame.data(), frame.size(), i));
    std::size_t n = 0;
    std::int64_t ts = 0;
    ASSERT_TRUE(image.Latch(out.data(), out.size(), &n, &ts));
  }
  struct mallinfo2 after = mallinfo2();
  const std::int64_t delta = static_cast<std::int64_t>(after.uordblks) -
                             static_cast<std::int64_t>(before.uordblks);
  EXPECT_LE(delta, 0) << "稳态循环发生了堆分配（" << delta << " B），违反运行期零分配";
#else
  GTEST_SKIP() << "mallinfo2 不可用（非 glibc），零分配检查跳过";
#endif
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
