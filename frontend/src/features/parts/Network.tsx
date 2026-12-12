import {useState} from 'react';
import {ChevronDown, ChevronRight, ShieldCheck} from 'lucide-react';

import {Render} from '@/components/Render.tsx';
import {Button} from '@/components/ui/button.tsx';
import {Card, CardContent} from '@/components/ui/card.tsx';

import {Status} from './Status.tsx';
import type {PartsSnapshot} from './types.ts';

export function Network({data}: {data: PartsSnapshot}) {
  const [selected, setSelected] = useState<string | null>(null);
  const node = data.nodes.find(n => n.id === selected);
  return (
    <Card>
      <CardContent className="space-y-4">
        <div className="flex flex-wrap items-center gap-2 sm:gap-5">
          <div className="inline-flex items-center gap-3">
            <div className="render-lg">
              <Render name="hub-on" />
            </div>
            <span className="font-medium">{data.hub.name}</span>
            <Status status={data.hub.status} />
          </div>
          {data.nodes.map(n => (
            <Button
              key={n.id}
              size="sm"
              variant={selected === n.id ? 'secondary' : 'ghost'}
              onClick={() => setSelected(selected === n.id ? null : n.id)}
              aria-expanded={selected === n.id}
            >
              <div className="render-lg">
                <Render name="bud-on" />
              </div>
              {n.name}
              <Status status={n.status} />
              {selected === n.id ? (
                <ChevronDown className="size-3" />
              ) : (
                <ChevronRight className="size-3" />
              )}
            </Button>
          ))}
        </div>
        {node && (
          <div className="network-item grid gap-5 rounded-lg border bg-muted/30 p-4 md:grid-cols-[minmax(0,3fr)_minmax(220px,1fr)]">
            <div className="grid grid-cols-2 gap-2 sm:grid-cols-3 lg:grid-cols-4">
              {node.sockets.map(socket => {
                const part = data.parts.find(p => p.id === socket.partId);
                return (
                  <div
                    key={socket.id}
                    className={`min-h-24 rounded-lg border p-3 ${part ? 'bg-background' : 'border-dashed'}`}
                  >
                    <div className="text-xs text-muted-foreground">
                      {socket.label}
                    </div>
                    <div className="mt-2 text-sm font-medium">
                      {part?.name ?? 'Empty'}
                    </div>
                    {part && <Status status={part.status} />}
                  </div>
                );
              })}
            </div>
            <div>
              <div className="flex items-center gap-2 text-sm font-semibold">
                <ShieldCheck className="size-4" />
                Node safety behavior
              </div>
              {node.fallbackActions.length ? (
                <ul className="mt-2 list-inside list-disc space-y-1 text-xs text-muted-foreground">
                  {node.fallbackActions.map((action, i) => (
                    <li key={i}>{action}</li>
                  ))}
                </ul>
              ) : (
                <p className="mt-2 text-xs text-muted-foreground">
                  No fallback actions reported.
                </p>
              )}
            </div>
          </div>
        )}
      </CardContent>
    </Card>
  );
}
