# BW1 review summary

Run **BW1 review summary** from the Actions tab on the fork’s default branch. Use the checkout SHAs from existing **Build** runs and the exact objdiff unit and split TU. For a pull request, use the tested checkout as the candidate and the first parent of the tested merge as the base. Leave the base run blank when the exact base has no report. The job will still show available measurements and split changes.

The automatic pilot runs after this fork finishes a Build for PR #33 and shows the Game.cpp summary. It verifies the tested merge and uses the first parent to find the exact base report. The Summary tab shows missing pairs as **Not compared**. Other pull requests can use the manual dispatch.

The workflow uses read-only Actions and contents permissions. It writes one step summary and reads tracked config files from a bare repository.

The upstream parser and regression helpers in this directory come from openblack/bw1-decomp at f496c3a7f0b9502259c2aa0dab5b8ac96a3081f7. The split checks mirror that revision’s lint ranges. The adapter supports objdiff 3.7.2 report schema 2.

A function name change is paired only when each revision has one report row and one primary function symbol at the same address with the same split owner. Score losses still appear as regressions. Ambiguous symbols and missing maps retain the ordinary objdiff comparison.
