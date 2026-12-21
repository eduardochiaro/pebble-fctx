// "On this page" outline in the right column, built from the page's h2 and h3
// headings, with the section being read highlighted.
document.addEventListener("DOMContentLoaded", () => {
  const heads = [...document.querySelectorAll(".main-content main :is(h2, h3)[id]")];
  if (heads.length < 2) return;

  const nav = document.createElement("nav");
  nav.className = "page-toc";
  nav.setAttribute("aria-label", "On this page");
  nav.innerHTML = '<p class="page-toc-title">On this page</p><ul></ul>';
  const links = heads.map((h) => {
    const li = document.createElement("li");
    li.className = "page-toc-" + h.tagName.toLowerCase();
    const a = document.createElement("a");
    a.href = "#" + h.id;
    a.textContent = h.textContent.trim();
    li.append(a);
    nav.lastChild.append(li);
    return a;
  });
  document.querySelector(".main-content-wrap").append(nav);

  // ponytail: scroll listener, fine for pages this size
  const update = () => {
    const atEnd = innerHeight + scrollY >= document.documentElement.scrollHeight - 2;
    const current = atEnd ? heads.length - 1 : heads.findLastIndex((h) => h.getBoundingClientRect().top < 100);
    links.forEach((a, i) => a.classList.toggle("active", i === current));
    // Long outlines scroll on their own: keep the active entry in view.
    const a = links[current];
    if (a && (a.offsetTop < nav.scrollTop || a.offsetTop + a.offsetHeight > nav.scrollTop + nav.clientHeight))
      nav.scrollTop = a.offsetTop - nav.clientHeight / 2;
  };
  addEventListener("scroll", update, { passive: true });
  update();
});
