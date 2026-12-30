// LLM maintained
// A click on a picture shows it in its full size, in front of the page. The arrow keys and the two buttons go to the
// other pictures, so an old picture or a photo can be compared with the view next to it.
// The pages load it before lang.js, which then also translates the buttons.
document.addEventListener('DOMContentLoaded', () => {
    const pictures = [...document.querySelectorAll('.article figure img')];
    const dialog = document.createElement('dialog');
    dialog.className = 'zoom';
    dialog.innerHTML = `
        <img alt="">
        <div class="caption"></div>
        <button type="button" class="previous" aria-label="Previous picture" data-de-aria-label="Voriges Bild">‹</button>
        <button type="button" class="next-picture" aria-label="Next picture" data-de-aria-label="Nächstes Bild">›</button>
        <button type="button" class="close" aria-label="Close" data-de-aria-label="Schließen">×</button>`;
    document.body.append(dialog);
    const large = dialog.querySelector('img');
    let current = 0;

    function show(index) {
        current = index;
        const picture = pictures[current];
        large.src = picture.src;
        large.alt = picture.alt;
        // in both languages, style.css hides one
        const captions = [...picture.closest('figure').querySelectorAll('figcaption')].map((from) => {
            const caption = document.createElement('p');
            caption.lang = from.lang;
            caption.innerHTML = from.innerHTML;
            return caption;
        });
        dialog.querySelector('.caption').replaceChildren(...captions);
    }

    // 'dir' is 1 or -1, pictures with text only exist in one language at a time, the others are hidden
    function step(dir) {
        let index = current;
        do {
            index = (index + dir + pictures.length) % pictures.length;
        } while (pictures[index].getClientRects().length === 0);
        show(index);
    }

    function open(index) {
        show(index);
        dialog.showModal();
    }

    pictures.forEach((picture, index) => {
        picture.tabIndex = 0;
        picture.setAttribute('role', 'button');
        picture.onclick = () => open(index);
        picture.onkeydown = (event) => {
            if (event.key === 'Enter' || event.key === ' ') {
                event.preventDefault();
                open(index);
            }
        };
    });
    dialog.onclick = (event) => {
        const button = event.target.closest('button');
        if (button?.className === 'previous') {
            step(-1);
        } else if (button?.className === 'next-picture') {
            step(1);
        } else {
            dialog.close();
        }
    };
    dialog.onkeydown = (event) => {
        if (event.key === 'ArrowLeft') {
            step(-1);
        } else if (event.key === 'ArrowRight') {
            step(1);
        }
    };
    // the page continues at the picture which was shown last
    dialog.onclose = () => {
        pictures[current].focus({ preventScroll: true });
        pictures[current].scrollIntoView({ block: 'nearest' });
    };
});
