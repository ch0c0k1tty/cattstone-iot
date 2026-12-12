import {useEffect, useReducer, useState} from 'react';

import {HUB_MODE} from '@/features/hub/token.ts';

import {newDraft, toRule, type Draft, type Shape} from './draft.ts';
import type {Automation, Rule} from './format.ts';
import {hubRules, problemFrom, type Problem} from './hub-rules.ts';
import type {Phrasebook} from './phrasebook.ts';
import {localRules, type Loaded} from './storage.ts';

// Drafts are held in memory, so reloading the page drops them. Saved
// automations go through `storage`, and the page changes only after it
// accepts them.
const storage = HUB_MODE ? hubRules : localRules;

/**
 * The key problemOf uses for a problem adding an automation, which has no id
 * yet.
 */
export const NEW_AUTOMATION = '';

/** Where loading stands. Once ready, it holds the phrasebook for the rules. */
type Status = 'loading' | {error: string} | {phrasebook: Phrasebook};

/** "Water fern" becomes "water-fern", with a number added if it is taken. */
export function newId(name: string, taken: string[]): string {
  const base =
    name
      .toLowerCase()
      .replace(/[^a-z0-9]+/g, '-')
      .replace(/^-|-$/g, '') || 'automation';
  let id = base;
  for (let n = 2; taken.includes(id); n++) id = `${base}-${n}`;
  return id;
}

/**
 * The next rule id in an automation: one past the highest of r1, r2 and so on.
 */
export function newRuleId(taken: string[]): string {
  const numbers = taken.map(id => Number(/^r(\d+)$/.exec(id)?.[1] ?? 0));
  return `r${Math.max(0, ...numbers) + 1}`;
}

/**
 * Runs one write per key at a time. A write asked for while its key is busy is
 * refused and returns false, so it never sends a body built before the
 * pending write's result arrived. `onChange` is told when a key starts or
 * stops being busy.
 */
export function oneAtATime(onChange: () => void) {
  const busy = new Set<string>();
  return {
    busy: (key: string) => busy.has(key),
    async run(key: string, write: () => Promise<boolean>) {
      if (busy.has(key)) return false;
      busy.add(key);
      onChange();
      try {
        return await write();
      } finally {
        busy.delete(key);
        onChange();
      }
    },
  };
}

/** Loads the stored automations into the page, or the reason it could not. */
function loadInto(
  setSaved: (loaded: Loaded) => void,
  setLoadError: (message: string | undefined) => void,
) {
  // problemFrom gives nothing for a lost sign-in, which brings back the
  // sign-in screen on its own.
  return storage
    .load()
    .then(setSaved, (error: unknown) =>
      setLoadError(problemFrom(error)?.message),
    );
}

export function useAutomations() {
  const [saved, setSaved] = useState(storage.initial);
  const [loadError, setLoadError] = useState<string>();
  const [drafts, setDrafts] = useState<Record<string, Draft[]>>({});
  const [problems, setProblems] = useState<Record<string, Problem | null>>({});
  const [, rerender] = useReducer((n: number) => n + 1, 0);
  const [writes] = useState(() => oneAtATime(rerender));

  useEffect(() => {
    if (!saved) void loadInto(setSaved, setLoadError);
  }, [saved]);

  const automations = saved?.doc.automations ?? [];
  const status: Status = saved
    ? {phrasebook: saved.phrasebook}
    : loadError
      ? {error: loadError}
      : 'loading';

  /**
   * Runs one storage call. On success it applies `change` to the page's copy
   * and clears the problem under `key`. On failure it keeps everything as it
   * was, records the problem, and returns false. While a call under `key`
   * is pending, another is refused and returns false.
   */
  function write(
    key: string,
    action: () => Promise<void>,
    change: (automations: Automation[]) => Automation[],
  ) {
    return writes.run(key, async () => {
      try {
        await action();
      } catch (error) {
        setProblems(all => ({...all, [key]: problemFrom(error)}));
        return false;
      }
      setSaved(
        loaded =>
          loaded && {
            ...loaded,
            doc: {...loaded.doc, automations: change(loaded.doc.automations)},
          },
      );
      setProblems(all => ({...all, [key]: null}));
      return true;
    });
  }

  const replace = (next: Automation) => (list: Automation[]) =>
    list.map(a => (a.id === next.id ? next : a));

  /** Stores the automation with its rules changed. */
  const putRules = (id: string, change: (rules: Rule[]) => Rule[]) => {
    const automation = automations.find(a => a.id === id);
    if (!automation) return Promise.resolve(false);
    const next = {...automation, rules: change(automation.rules)};
    return write(id, () => storage.put(next), replace(next));
  };

  const changeDrafts = (id: string, change: (list: Draft[]) => Draft[]) =>
    setDrafts(all => ({...all, [id]: change(all[id] ?? [])}));

  const draftsOf = (id: string) => drafts[id] ?? [];
  const without =
    (ruleId: string) =>
    <T extends {id: string}>(list: T[]) =>
      list.filter(item => item.id !== ruleId);

  return {
    status,
    automations,
    draftsOf,
    problemOf: (key: string) => problems[key] ?? null,
    /** Whether a write under this key is waiting for storage. */
    busy: writes.busy,

    /**
     * Adds an automation and returns its id, or undefined when storage refused
     * it.
     */
    async addAutomation(name: string): Promise<string | undefined> {
      const id = newId(
        name,
        automations.map(a => a.id),
      );
      const automation = {id, name, rules: []};
      const added = await write(
        NEW_AUTOMATION,
        () => storage.create(automation),
        list => [...list, automation],
      );
      // A taken id means another device added one: show it, so the next try
      // picks a free id.
      if (!added) void loadInto(setSaved, setLoadError);
      return added ? id : undefined;
    },

    async deleteAutomation(id: string) {
      const removed = await write(
        id,
        () => storage.remove(id),
        list => list.filter(a => a.id !== id),
      );
      if (removed) changeDrafts(id, () => []);
    },

    addDraft(automationId: string, shape: Shape): Draft {
      const rules = automations.find(a => a.id === automationId)?.rules ?? [];
      const taken = [...rules, ...draftsOf(automationId)].map(r => r.id);
      const draft = newDraft(shape, newRuleId(taken));
      changeDrafts(automationId, list => [...list, draft]);
      return draft;
    },

    /** Stores a draft, starting one if the rule had none. */
    putDraft(automationId: string, draft: Draft) {
      changeDrafts(automationId, list =>
        list.some(d => d.id === draft.id)
          ? list.map(d => (d.id === draft.id ? draft : d))
          : [...list, draft],
      );
    },

    discardDraft(automationId: string, ruleId: string) {
      changeDrafts(automationId, without(ruleId));
    },

    async deleteRule(automationId: string, ruleId: string) {
      if (await putRules(automationId, without(ruleId))) {
        changeDrafts(automationId, without(ruleId));
      }
    },

    /** Saves every complete draft. Drafts with empty spots stay drafts. */
    async save(automationId: string) {
      if (!saved) return;
      const complete = draftsOf(automationId).flatMap(
        d => toRule(d, saved.phrasebook) ?? [],
      );
      const stored = await putRules(automationId, rules => [
        ...rules.map(r => complete.find(rule => rule.id === r.id) ?? r),
        ...complete.filter(rule => !rules.some(r => r.id === rule.id)),
      ]);
      if (!stored) return;
      const savedIds = new Set(complete.map(rule => rule.id));
      changeDrafts(automationId, list => list.filter(d => !savedIds.has(d.id)));
    },
  };
}
