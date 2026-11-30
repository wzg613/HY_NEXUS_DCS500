import { describe, expect, it } from 'vitest';
import { render, screen } from '@testing-library/react';
import Login from './Login';

describe('Login', () => {
  it('renders connection fields', () => {
    render(<Login />);
    expect(screen.getByText('Nexus DCS 工程站')).toBeInTheDocument();
    expect(screen.getByLabelText('管理器地址')).toBeInTheDocument();
    expect(screen.getByRole('button', { name: '登录' })).toBeInTheDocument();
  });
});
