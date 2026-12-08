# Anypedia content policy

Anypedia articles are written by an AI model, not by people. These rules are built into the software that writes them (`scripts/lib/policy.mjs` and `scripts/lib/article.mjs`), and they are the rules for anyone asking for an article.

## Sources come first

- An article is written only from public web pages that the research step could read. The model is told not to use anything else it "knows".
- Every paragraph must cite one of those pages. Paragraphs without a citation are deleted before publishing.
- Numbers and names in a paragraph must appear in the facts taken from the sources. Paragraphs that fail this check are deleted.
- A topic needs at least two usable sources from two different websites. If they cannot be found, no article is written.
- People-search and data-broker sites are never used as sources. Pages behind sign-in walls and personal social-media profiles are skipped.
- Pages whose `robots.txt` asks robots to stay away are not read.

## Articles about people

- Anypedia writes about a person only in connection with a public role: something they make, run, publish or perform.
- It does not write about private individuals. If the public sources describe no public role, the request is turned down.
- It does not write about children. If the sources suggest the person is under 18, the request is turned down.
- Articles about people leave out:
  - home addresses and where the person lives
  - phone numbers and email addresses
  - age and birth date
  - family members and relationships
  - health
  - religion and sexuality
  - income and net worth
  - accusations, arrests, lawsuits and other legal trouble
- Every article about a living person is labelled as one.

These filters are deliberately blunt. They sometimes remove harmless sentences. That is the intended trade: an automatic system should say too little about a person rather than too much.

## Every article

- Contact details (phone numbers, email addresses) are removed from every article.
- Every AI-written article carries a notice saying that it was written by an AI model, has not been reviewed, and may contain mistakes.

## Accuracy

AI models make mistakes, including confident ones. Public sources can be wrong or out of date. Treat an Anypedia article as a starting point and check its references.

## Corrections and removal

If an article is about you, your work or your organisation and something is wrong, or you want the article taken down, open a **Correction or removal** issue in this repository. Do not put private information in the issue: it is public.

Removal requests about living people are honoured. A removed subject is added to a block list so that it is not written again.

## What requests are refused

- Topics that are web addresses, email addresses, phone numbers or street addresses.
- Requests for private information about a person.
- Subjects on the block list.
- Hand-written pages (they are never overwritten automatically).

## Independence

Anypedia is an independent project. It is not affiliated with Wikipedia or the Wikimedia Foundation.
