import { expect, test } from '@playwright/test';

test('工作台：布局/折叠/属性/上下文菜单', async ({ page }) => {
  await page.goto('/');
  await page.locator('input[type="password"]').fill('Nexus@Scada2026');
  await page.getByRole('button', { name: '登录' }).click();
  await page.getByRole('button', { name: '平台模式' }).click();
  await page.waitForTimeout(1500);

  await expect(page.locator('.wb-tree')).toBeVisible();
  await expect(page.locator('.wb-tabs')).toBeVisible();
  await expect(page.locator('.wb-status')).toContainText('控制器');
  await expect(page.locator('.wb-cmdbar')).toContainText('构建');

  // 折叠/展开项目树
  await page.locator('.wb-tree button[title="折叠"]').click();
  await expect(page.locator('.wb-rail[title="展开项目树"]')).toBeVisible();
  await page.locator('.wb-rail[title="展开项目树"]').click();
  await expect(page.locator('.wb-tree')).toBeVisible();

  // 属性检查器
  await page.getByRole('button', { name: '属性', exact: true }).click();
  await expect(page.locator('.props')).toContainText('项目 ID');

  // 工具箱插入
  await page.getByRole('button', { name: '工具箱', exact: true }).click();
  await page.getByRole('button', { name: 'IF … END_IF' }).click();
  await expect(page.locator('.wb-tab .dirty-dot')).toBeVisible();

  // 项目符号搜索
  await page.getByRole('button', { name: '搜索' }).click();
  await page.getByPlaceholder('变量 / POU / 标签 / 代码').fill('Start');
  await page.locator('.modal').getByRole('button', { name: '搜索' }).click();
  await expect(page.locator('.modal .table')).toContainText('Start');
  await page.locator('.modal').getByRole('button', { name: '关闭' }).click();

  // POU 右键菜单
  await page.locator('.tree-row.pou').first().click({ button: 'right' });
  await expect(page.getByRole('button', { name: '重命名' })).toBeVisible();
  await page.keyboard.press('Escape');
  await page.mouse.click(600, 300);

  await page.screenshot({ path: 'test-results/workbench.png', fullPage: true });
});
