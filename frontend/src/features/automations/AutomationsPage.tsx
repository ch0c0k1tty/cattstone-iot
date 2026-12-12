import {useState, type FormEvent} from 'react';

import {Notice} from '@/components/Notice.tsx';
import {PageHeader} from '@/components/PageHeader.tsx';
import {Button} from '@/components/ui/button.tsx';
import {Card} from '@/components/ui/card.tsx';
import {Input} from '@/components/ui/input.tsx';
import {
  fromRule,
  newDraft,
  toRule,
  type Draft,
  type Shape,
} from '@/features/automations/draft.ts';
import type {Automation} from '@/features/automations/format.ts';
import type {Phrasebook} from '@/features/automations/phrasebook.ts';
import {RuleCard, Sentence} from '@/features/automations/RuleCard.tsx';
import {firstHole, openerKey} from '@/features/automations/sentence.ts';
import {
  NEW_AUTOMATION,
  useAutomations,
} from '@/features/automations/use-automations.ts';

const SHAPES: Shape[] = ['while', 'every', 'at'];

export function AutomationsPage() {
  const store = useAutomations();
  const [selectedId, setSelectedId] = useState<string>();

  const automation =
    store.automations.find(a => a.id === selectedId) ?? store.automations[0];
  const {status} = store;

  const addAutomation = async (name: string) => {
    const id = await store.addAutomation(name);
    if (id) setSelectedId(id);
  };

  return (
    <div className="space-y-6">
      <PageHeader
        title="Automations"
        description="Rules that look after your space on their own."
      />

      <div className="grid gap-6 md:grid-cols-[14rem_1fr]">
        <nav className="flex flex-col gap-1" aria-label="Automations">
          {store.automations.map(a => (
            <Button
              key={a.id}
              variant={a.id === automation?.id ? 'secondary' : 'ghost'}
              className="justify-start"
              aria-current={a.id === automation?.id ? 'page' : undefined}
              onClick={() => setSelectedId(a.id)}
            >
              {a.name}
            </Button>
          ))}
          <NewAutomation onAdd={addAutomation} />
          <Problem text={store.problemOf(NEW_AUTOMATION)?.message} />
        </nav>

        {status === 'loading' ? (
          <p role="status" className="text-sm text-muted-foreground">
            Loading automations…
          </p>
        ) : 'error' in status ? (
          <Problem text={status.error} />
        ) : automation ? (
          <AutomationRules
            key={automation.id}
            automation={automation}
            phrasebook={status.phrasebook}
            store={store}
          />
        ) : (
          <p className="text-sm text-muted-foreground">
            Add an automation to start.
          </p>
        )}
      </div>
    </div>
  );
}

function AutomationRules({
  automation,
  phrasebook,
  store,
}: {
  automation: Automation;
  phrasebook: Phrasebook;
  store: ReturnType<typeof useAutomations>;
}) {
  // The one open menu: a rule, and a token's key within it.
  const [open, setOpen] = useState<{ruleId: string; key: string} | null>(null);

  const openNextHole = (draft: Draft) => {
    const hole = firstHole(draft, phrasebook);
    setOpen(hole ? {ruleId: draft.id, key: openerKey(hole)} : null);
  };

  const drafts = store.draftsOf(automation.id);
  const busy = store.busy(automation.id);
  const problem = store.problemOf(automation.id);
  const problemFor = (ruleId: string) =>
    problem?.ruleId === ruleId ? problem.message : undefined;
  const draftOf = (id: string) => drafts.find(d => d.id === id);
  // Saved rules show their draft while they have one. New drafts come last.
  const cards = [
    ...automation.rules.map(rule => draftOf(rule.id) ?? fromRule(rule)),
    ...drafts.filter(d => !automation.rules.some(r => r.id === d.id)),
  ];

  const deleteAutomation = () => {
    if (window.confirm(`Delete ${automation.name} and all its rules?`)) {
      store.deleteAutomation(automation.id);
    }
  };

  return (
    <section className="space-y-3" aria-label={automation.name}>
      <div className="flex flex-wrap items-center gap-3">
        <h2 className="text-xl font-semibold">{automation.name}</h2>
        <Button
          variant="ghost"
          size="sm"
          disabled={busy}
          onClick={deleteAutomation}
        >
          Delete automation
        </Button>
        <div className="ml-auto flex items-center gap-3">
          {drafts.length > 0 && (
            <span className="text-xs text-muted-foreground">
              {drafts.length} unsaved
            </span>
          )}
          <Button
            disabled={busy || !drafts.some(d => toRule(d, phrasebook))}
            onClick={() => store.save(automation.id)}
          >
            Save
          </Button>
        </div>
      </div>
      {problem?.ruleId === null && <Problem text={problem.message} />}

      {cards.map(draft => (
        <RuleCard
          key={draft.id}
          draft={draft}
          phrasebook={phrasebook}
          unsaved={draftOf(draft.id) !== undefined}
          busy={busy}
          problem={problemFor(draft.id)}
          open={open?.ruleId === draft.id ? open.key : null}
          onOpen={key => setOpen(key ? {ruleId: draft.id, key} : null)}
          onChange={next => {
            store.putDraft(automation.id, next);
            openNextHole(next);
          }}
          onDiscard={() => store.discardDraft(automation.id, draft.id)}
          onDelete={() => {
            if (window.confirm('Delete this rule?')) {
              store.deleteRule(automation.id, draft.id);
            }
          }}
        />
      ))}

      <Card className="gap-1 px-4">
        <p className="text-xs text-muted-foreground">Add a rule</p>
        {SHAPES.map(shape => (
          <button
            key={shape}
            className="cursor-pointer rounded-md px-2 text-left hover:bg-accent"
            onClick={() => openNextHole(store.addDraft(automation.id, shape))}
          >
            <Sentence draft={newDraft(shape, '')} phrasebook={phrasebook} />
          </button>
        ))}
      </Card>
    </section>
  );
}

function Problem({text}: {text: string | undefined}) {
  return text ? <Notice tone="destructive">{text}</Notice> : null;
}

function NewAutomation({onAdd}: {onAdd: (name: string) => void}) {
  const [name, setName] = useState('');
  const submit = (event: FormEvent) => {
    event.preventDefault();
    if (!name.trim()) return;
    onAdd(name.trim());
    setName('');
  };
  return (
    <form className="mt-2 flex gap-1" onSubmit={submit}>
      <Input
        value={name}
        placeholder="New automation"
        aria-label="New automation name"
        onChange={event => setName(event.target.value)}
      />
      <Button type="submit" variant="outline" disabled={!name.trim()}>
        Add
      </Button>
    </form>
  );
}
