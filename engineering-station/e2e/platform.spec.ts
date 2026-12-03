import { expect, test } from '@playwright/test';

test('平台：登录→工程→编译→下载→在线值', async ({ page }) => {
  await page.goto('/');
  await page.locator('input[type="password"]').fill('Nexus@Scada2026');
  await page.getByRole('button', { name: '登录' }).click();
  await page.getByRole('button', { name: '平台模式' }).click();

  await page.locator('.tree-row.project', { hasText: 'demo' }).first().click();
  await expect(page.getByText('y := x + z + 2.0;')).toBeVisible({ timeout: 15000 });

  await page.getByRole('button', { name: '编译项目' }).click();
  await expect(page.getByText(/编译成功|编译通过|已编译/).first()).toBeVisible({ timeout: 15000 });

  const download = page.waitForResponse((r) => r.url().includes('/download') && r.request().method() === 'POST');
  await page.getByRole('button', { name: '下载到控制器' }).click();
  const res = await download;
  expect(res.ok()).toBeTruthy();
  await expect(page.getByText(/已下载并激活/)).toBeVisible({ timeout: 15000 });

  await expect(page.locator('td').filter({ hasText: /^\d+\.\d{3}$/ }).first()).toBeVisible({ timeout: 20000 });
  await expect(page.getByText('unreachable')).toHaveCount(0);
  await expect(page.getByText('PLC1-EDIT', { exact: true })).toBeVisible();
  await page.screenshot({ path: 'test-results/platform-e2e.png', fullPage: true });
});
