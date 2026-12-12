import {Moon, Sun} from 'lucide-react';

import {Button} from '@/components/ui/button.tsx';

import {useTheme} from './ThemeProvider.tsx';

/** Switches between light and dark, starting from what the system uses. */
export function ThemeToggle() {
  const {resolvedTheme, toggleTheme} = useTheme();
  const dark = resolvedTheme === 'dark';

  return (
    <Button
      variant="ghost"
      size="icon"
      aria-label="Toggle dark mode"
      aria-pressed={dark}
      onClick={toggleTheme}
    >
      {dark ? <Moon className="size-4" /> : <Sun className="size-4" />}
    </Button>
  );
}
