# Agent instructions for the dashboard

Work in steps the person you are helping can follow and review.

- Read [README.md](README.md) before changing code, and follow its rules for layout, names, components and styling.
- Reuse what exists. Check `src/components/`, `src/components/ui/` and `src/lib/` before writing a new component or helper, and follow the pattern of the nearest similar code.
- Ask before adding or upgrading a dependency.
- Keep each change small and within the task. Mention problems you notice elsewhere instead of fixing them.
- Before a change, say what you will change and why. After it, explain what changed in plain words, file by file.
- When you are unsure what the person wants, ask.
- Before calling a change done, run `npm run typecheck`, `npm run lint`, `npm run format:check`, `npm test` and `npm run build:hub` in this folder, and report the results. Fix a failing check at its cause. Never disable a lint rule or skip a test to make a check pass.
- Branches, commits and pull requests follow [CONTRIBUTING.md](../CONTRIBUTING.md).
