import type {ConnectionStatus} from './types.ts';

export function Status({status}: {status: ConnectionStatus}) {
  return (
    <span className="inline-flex items-center gap-1.5 text-xs text-muted-foreground">
      <span
        className={`size-2 rounded-full ${status === 'online' ? 'bg-emerald-500' : status === 'offline' ? 'bg-amber-500' : 'border border-muted-foreground'}`}
      />
      {status === 'online'
        ? 'Online'
        : status === 'offline'
          ? 'Offline'
          : 'Unknown'}
    </span>
  );
}
