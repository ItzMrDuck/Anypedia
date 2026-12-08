# Anypedia

An encyclopedia of anything, written by an AI model from public sources. The whole thing lives in one GitHub repository:

- **GitHub Pages** serves the website.
- **GitHub Actions** researches topics and writes the articles, using an open-source AI model that runs inside the job. No API key, no server, no cost on a public repository.

Anypedia is an independent project. It is not affiliated with Wikipedia or the Wikimedia Foundation.

## Put it online

1. **Create a repository.** On GitHub, make a new **public** repository called `Anypedia`. Public matters: GitHub Actions is free and unlimited on public repositories.

2. **Add these files.** Everything in this folder goes in the top level of the repository, including the hidden `.github` folder (the automation) and the `.nojekyll` file.

   With git:

   ```bash
   cd Anypedia
   git init -b main
   git add -A
   git commit -m "Anypedia"
   git remote add origin https://github.com/YOUR-NAME/Anypedia.git
   git push -u origin main
   ```

   Or in the browser: open the repository, choose **Add file > Upload files**, and drag in everything *inside* this folder (not the folder itself). On a Mac, press Cmd+Shift+. in Finder first so `.github` and `.nojekyll` are visible.

3. **Turn on GitHub Pages.** Repository **Settings > Pages**. Under "Build and deployment", set Source to **Deploy from a branch**, Branch to **main** and folder **/ (root)**, then Save.

4. **Open the site** a minute or two later at `https://YOUR-NAME.github.io/Anypedia/`.

That is all the setup. The site finds its own repository from its address. If you use a custom domain, put the repository name in `assets/config.js`.

## Write the first article

On the site, choose **Request an article**, fill in the form and press **Continue on GitHub**, then submit the issue that opens. Or go to the repository's **Actions** tab, pick **Write an article** and press **Run workflow**.

The job then:

1. **Researches.** Reads the links you gave, runs a web search, and checks Wikipedia for a matching page. It respects `robots.txt`, and never uses people-search or data-broker sites.
2. **Extracts facts.** The model lists what each page says about the topic, with the date each fact became true. Facts containing names or numbers that are not in the page are discarded.
3. **Writes.** The model writes the article from that fact list only.
4. **Checks.** Code removes every paragraph that cites no source, mentions names or numbers missing from the facts, or breaks the [content policy](CONTENT_POLICY.md).
5. **Publishes.** The article is saved to `data/articles/`, the site updates, and the request is answered with a link (or with the reason nothing was written).

A run usually takes 15 to 40 minutes, because the model runs on a shared 4-core machine with no graphics card. Giving two or three good links with the request is the single best way to get a good article, especially for small or local subjects.

## Who can request articles

| Who | What happens |
| --- | --- |
| You, and collaborators on the repository | The article is written straight away. |
| Anyone else | The request waits. Add the `approved` label to the issue and it runs. |

To let anyone's requests run without approval, add a repository variable `ANYPEDIA_OPEN_REQUESTS` with the value `true` (**Settings > Secrets and variables > Actions > Variables**). Think before doing this: every request then publishes a page on your site without you seeing it first.

## Corrections and removals

People can ask for a correction or removal with the **Correction or removal** issue form (linked from every article and from the content policy page).

To take an article down: **Actions > Remove an article > Run workflow**, type the title. By default the subject is also added to `data/blocklist.json`, so it is never written again. You are the publisher of this site, so honour removal requests from people an article is about.

To fix an article by hand, edit its file in `data/articles/` on GitHub. Add `"locked": true` to the file if you do not want the weekly refresh to overwrite your edit.

## It maintains itself

Every Monday the **Refresh old articles** workflow rewrites the AI-written articles that have gone longest without an update (two per week by default; set the variable `ANYPEDIA_REFRESH_COUNT` to change that). Every version of every article stays in the repository history, and each article's **View history** tab opens it.

GitHub pauses scheduled workflows in a public repository after 60 days with no activity in it. If that happens, one click on the Actions tab turns the workflow back on.

## Dating Mode

Every paragraph, infobox value and timeline entry in an article file carries the date it became true (`"from"`), and optionally the date it stopped being true (`"until"`). Dating Mode shows the article as of a chosen date by hiding everything dated later. Sources published after the chosen date have their titles hidden, so they do not give the future away.

Readers can type a date, drag the year slider, pick a key date, or click a date in an article's timeline. The date goes into the page address (`&asof=1985-06-01`), so a rewound article can be shared.

The sample article *Voyager 1* shows what a well-dated article can do, including a sentence that is replaced by another as events move on. The AI-written articles date each paragraph but do not write replacement sentences.

## Accessibility

- "Jump to content" link, landmarks and a proper heading outline for screen readers.
- Everything works from the keyboard, with visible focus. Access keys: F search, Z main page, X random article, R recent changes.
- Appearance panel: text size (small, standard, large), page width, light / dark / automatic color, underlined links. Choices are remembered.
- Follows the device settings for dark mode, reduced motion, increased contrast and Windows high-contrast mode.
- Citation pop-ups work on hover and on keyboard focus, and close with Escape.
- Reflows down to phone width, and has a print layout.

## Settings

All optional. Set them under **Settings > Secrets and variables > Actions**.

| Name | Kind | What it does |
| --- | --- | --- |
| `ANYPEDIA_MODEL` | Variable | Which Ollama model to run. Default `gemma3:4b`. |
| `ANYPEDIA_OPEN_REQUESTS` | Variable | `true` lets anyone's request run without approval. |
| `ANYPEDIA_REFRESH_COUNT` | Variable | Articles rewritten per weekly refresh. Default `2`. |
| `ANYPEDIA_SITE_URL` | Variable | Your site's address, if it is on a custom domain. |
| `ANYPEDIA_LLM_THINK` | Variable | Set to `false` if you pick a "thinking" model such as `qwen3.5:4b`, so it does not spend minutes thinking out loud. |
| `TAVILY_API_KEY` | Secret | Uses Tavily for web search instead of DuckDuckGo (see below). |
| `LLM_API_KEY` | Secret | Uses a hosted model instead of the built-in one. Needs the next two as well. |
| `LLM_BASE_URL` | Variable | Address of an OpenAI-compatible API, ending before `/chat/completions`. |
| `LLM_MODEL` | Variable | Model name at that service. |

### Using a different model

The default, `gemma3:4b`, is a small open-source model chosen because it fits and runs at a usable speed on GitHub's free machines. Any model from the [Ollama library](https://ollama.com/library) that fits in about 10 GB of memory will work; bigger models write better and run slower.

If you would rather use a hosted model (faster and usually better), set `LLM_API_KEY`, `LLM_BASE_URL` and `LLM_MODEL`. Any service with an OpenAI-compatible chat API works. The job then skips installing Ollama.

(GitHub used to offer free models of its own, "GitHub Models", but retired that service on 30 July 2026. That is why Anypedia runs an open-source model inside the job instead.)

### Better research

Without a key, Anypedia searches with DuckDuckGo's plain HTML page. That can be unreliable from GitHub's servers. Two ways to help:

- Paste links into the request. They are always read first.
- Create a free [Tavily](https://tavily.com) account and save its key as the secret `TAVILY_API_KEY`.

## What is in here

```
index.html, assets/        the website (no build step)
data/articles/*.json       one file per article
data/index.json            list of articles, rebuilt automatically
data/blocklist.json        subjects that must never be written
scripts/                   the research and writing pipeline (plain Node.js, no packages to install)
scripts/test/              offline tests:  node scripts/test/run.mjs
.github/workflows/         Write an article, Refresh old articles, Remove an article
.github/ISSUE_TEMPLATE/    the request and removal forms
CONTENT_POLICY.md          the rules, in plain language
```

To preview the site on your own computer, run `python3 -m http.server` in this folder and open `http://localhost:8000`. (Opening `index.html` directly does not work, because browsers will not let a page read data files from disk.)

## If something goes wrong

**The site does not update after an article is written.** Check **Settings > Pages** is set to *Deploy from a branch*, *main*, */ (root)*. Then look at the Actions tab for a "pages build and deployment" run. Making any small commit to `main` also forces a rebuild.

**"Write an article" fails at "Publish" with a permission error.** Go to **Settings > Actions > General > Workflow permissions**, choose **Read and write permissions**, and save.

**The request was answered "Found 0 usable public sources".** The web search did not work or found nothing. Request again with links, or add a Tavily key.

**The article is thin or misses things.** That is the small model and the strict checks. Give better links, or switch to a stronger model.

**A request did nothing.** The issue title must start with `Article request:`. Requests from people who are not collaborators need the `approved` label.

## Be a good publisher

Articles are published without a human reading them first. AI models make mistakes, including confident ones. The safeguards in `scripts/lib/policy.mjs` are there to keep the site from publishing private details or unsupported claims about real people; if you loosen them, you are responsible for what the site then says about people. Read what your site publishes, and act on correction and removal requests.
