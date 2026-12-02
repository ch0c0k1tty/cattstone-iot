import {useEffect, useState} from 'react';

import {fromRule, newDraft, toRule, type Draft, type Shape} from './draft.ts';
import type {Rule, RuleDocument} from './format.ts';
import {tokens} from './sentence.ts';

// Saved automations live in this browser until the hub stores them. Drafts
// are held in memory, so reloading the page drops them.
const STORAGE_KEY = 'mitty-automations';

export const SAMPLE: RuleDocument = {
  version: 1,
  automations: [
    {
      id: 'water-fern',
      name: 'Water fern',
      rules: [
        {
          id: 'r1',
          kind: 'when',
          trigger: {every: '30m'},
          onlyIf: {reading: 'fern-soil', below: 30},
          do: [{part: 'plant-pump', value: 'on', for: '10s'}],
        },
        {
          id: 'r2',
          kind: 'never',
          part: 'plant-pump',
          value: 'on',
          while: {reading: 'tank', below: 15},
        },
        {
          id: 'r3',
          kind: 'alert',
          message: 'Refill the plant tank',
          while: {reading: 'tank', below: 15},
        },
      ],
    },
  ],
};

/** The stored document, or the sample when there is none this editor can read. */
export function load(stored: string | null): RuleDocument {
  try {
    const doc = JSON.parse(stored ?? 'null') as RuleDocument | null;
    if (doc?.version === 1) {
      // Reading every rule throws on a document the page could not show.
      for (const automation of doc.automations) {
        automation.rules.forEach(rule => tokens(fromRule(rule)));
      }
      return doc;
    }
  } catch {
    // Falls through to the sample.
  }
  return SAMPLE;
}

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

/** The next rule id in an automation: one past the highest of r1, r2 and so on. */
export function newRuleId(taken: string[]): string {
  const numbers = taken.map(id => Number(/^r(\d+)$/.exec(id)?.[1] ?? 0));
  return `r${Math.max(0, ...numbers) + 1}`;
}

function read(): RuleDocument {
  try {
    return load(localStorage.getItem(STORAGE_KEY));
  } catch {
    return SAMPLE;
  }
}

export function useAutomations() {
  const [saved, setSaved] = useState(read);
  const [drafts, setDrafts] = useState<Record<string, Draft[]>>({});

  useEffect(() => {
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(saved));
    } catch {
      // Without storage, changes last until the page reloads.
    }
  }, [saved]);

  const changeRules = (id: string, change: (rules: Rule[]) => Rule[]) =>
    setSaved(doc => ({
      ...doc,
      automations: doc.automations.map(a =>
        a.id === id ? {...a, rules: change(a.rules)} : a,
      ),
    }));

  const changeDrafts = (id: string, change: (list: Draft[]) => Draft[]) =>
    setDrafts(all => ({...all, [id]: change(all[id] ?? [])}));

  const draftsOf = (id: string) => drafts[id] ?? [];
  const without =
    (ruleId: string) =>
    <T extends {id: string}>(list: T[]) =>
      list.filter(item => item.id !== ruleId);

  return {
    automations: saved.automations,
    draftsOf,

    addAutomation(name: string): string {
      const id = newId(
        name,
        saved.automations.map(a => a.id),
      );
      setSaved(doc => ({
        ...doc,
        automations: [...doc.automations, {id, name, rules: []}],
      }));
      return id;
    },

    deleteAutomation(id: string) {
      setSaved(doc => ({
        ...doc,
        automations: doc.automations.filter(a => a.id !== id),
      }));
      changeDrafts(id, () => []);
    },

    addDraft(automationId: string, shape: Shape): Draft {
      const rules =
        saved.automations.find(a => a.id === automationId)?.rules ?? [];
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

    deleteRule(automationId: string, ruleId: string) {
      changeRules(automationId, without(ruleId));
      changeDrafts(automationId, without(ruleId));
    },

    /** Saves every complete draft. Drafts with empty spots stay drafts. */
    save(automationId: string) {
      const complete = draftsOf(automationId).flatMap(d => toRule(d) ?? []);
      changeRules(automationId, rules => [
        ...rules.map(r => complete.find(rule => rule.id === r.id) ?? r),
        ...complete.filter(rule => !rules.some(r => r.id === rule.id)),
      ]);
      const savedIds = new Set(complete.map(rule => rule.id));
      changeDrafts(automationId, list => list.filter(d => !savedIds.has(d.id)));
    },
  };
}
