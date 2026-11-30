import { expect, test } from '@playwright/test';

test('login page renders', async ({ page }) => {
  await page.goto('/');
  await expect(page.getByText('Nexus DCS 工程站')).toBeVisible();
  await expect(page.getByRole('button', { name: '登录' })).toBeVisible();
});
