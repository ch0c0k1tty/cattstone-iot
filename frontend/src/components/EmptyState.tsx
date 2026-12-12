import type {ComponentProps} from 'react';

import {cn} from '@/lib/utils.ts';

/** A bordered box standing in for content that is loading or missing. */
export function EmptyState({className, ...props}: ComponentProps<'div'>) {
  return (
    <div
      className={cn(
        'rounded-lg border p-8 text-sm text-muted-foreground',
        className,
      )}
      {...props}
    />
  );
}
