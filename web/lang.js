// LLM maintained
// The language of the web pages, and of the program they start. All texts are in the pages in both languages, each
// with a lang attribute, and style.css hides the other one. The choice is in the URL (?lang=de), like the options of
// the program.
const LANGUAGES = {
    en: {
        name: 'English',
        flag: `<rect width="60" height="40" fill="#1d3a7c"/>
            <path d="M0 0 60 40M60 0 0 40" stroke="#fff" stroke-width="8"/>
            <path d="M0 0 30 20M60 40 30 20M60 0 30 20M0 40 30 20" stroke="#c8102e" stroke-width="3"/>
            <path d="M30 0v40M0 20h60" stroke="#fff" stroke-width="13"/>
            <path d="M30 0v40M0 20h60" stroke="#c8102e" stroke-width="8"/>`,
    },
    de: {
        name: 'Deutsch',
        flag: `<rect width="60" height="40" fill="#f7c82d"/><rect width="60" height="26.7" fill="#d42a1e"/>
            <rect width="60" height="13.3" fill="#1a1a1a"/>`,
    },
};

const pageOptions = new URLSearchParams(location.search);

function setLanguage(lang) {
    document.documentElement.lang = lang;
    pageOptions.set('lang', lang);
}

// all links which have to keep the language and the other options
function updateLinks() {
    for (const link of document.querySelectorAll('a[data-options]')) {
        link.search = pageOptions;
    }
}

function updatePage() {
    const lang = document.documentElement.lang;
    updateLinks();
    // attributes can't have two languages, so the German text is in data-de-alt, data-de-title and so on
    for (const name of ['alt', 'title', 'aria-label', 'content']) {
        for (const element of document.querySelectorAll(`[data-de-${name}]`)) {
            if (!element.hasAttribute(`data-en-${name}`)) {
                element.setAttribute(`data-en-${name}`, element.getAttribute(name));
            }
            element.setAttribute(name, element.getAttribute(`data-${lang}-${name}`));
        }
    }
    const title = document.querySelector('title');
    title.dataset.en ??= title.textContent;
    title.textContent = lang === 'de' ? title.dataset.de ?? title.dataset.en : title.dataset.en;
    for (const button of document.querySelectorAll('#languages button')) {
        button.setAttribute('aria-pressed', button.lang === lang);
    }
}

// This runs before the page is visible. Without a choice, it's the language of the browser.
setLanguage((pageOptions.get('lang') ?? navigator.language).toLowerCase().startsWith('de') ? 'de' : 'en');

document.addEventListener('DOMContentLoaded', () => {
    const list = document.getElementById('languages');
    for (const [lang, { name, flag }] of Object.entries(LANGUAGES)) {
        const button = document.createElement('button');
        button.type = 'button';
        button.lang = lang;
        button.title = name;
        button.setAttribute('aria-label', name);
        button.innerHTML = `<svg viewBox="0 0 60 40" aria-hidden="true">${flag}</svg>`;
        button.onclick = () => {
            setLanguage(lang);
            // the choice is still there after a reload
            history.replaceState(null, '', `?${pageOptions}${location.hash}`);
            updatePage();
        };
        list.append(button);
    }
    updatePage();
});
