import type {LucideIcon} from 'lucide-react';
import type {ReactNode} from 'react';

import {cn} from '@/lib/utils.ts';

const TONES = {
  default: '',
  muted: 'bg-muted/30 text-muted-foreground',
  destructive: 'border-destructive/40 text-destructive',
};

/**
 * A one-line message in a bordered box. Only the destructive tone is announced
 * to screen readers as an alert.
 */
export function Notice({
  tone = 'default',
  icon: Icon,
  children,
}: {
  tone?: keyof typeof TONES;
  icon?: LucideIcon;
  children: ReactNode;
}) {
  return (
    <div
      role={tone === 'destructive' ? 'alert' : undefined}
      className={cn(
        'flex items-center gap-2 rounded-lg border p-3 text-sm',
        TONES[tone],
      )}
    >
      {Icon && <Icon className="size-4 shrink-0" />}
      <div>{children}</div>
    </div>
  );
}
