(function () {
  var root = document.getElementById("mishCarousel");
  if (!root) return;

  var shots = [
    { src: "/images/listen_now.webp", title: "listen now" },
    { src: "/images/nowplaying.webp", title: "now playing" },
    { src: "/images/albums.webp", title: "albums" },
    { src: "/images/artists.webp", title: "artists" },
    { src: "/images/songs.webp", title: "songs" },
    { src: "/images/search.webp", title: "search" },
    { src: "/images/visualizer.webp", title: "visualizer: portal" },
    { src: "/images/visualizercalm.webp", title: "visualizer: calm" }
  ];
  var n = shots.length;
  var reduce = window.matchMedia("(prefers-reduced-motion: reduce)").matches;

  function el(tag, cls) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    return e;
  }

  // main slider
  var main = el("div", "carousel-main");

  var prevBtn = el("button", "carousel-btn");
  prevBtn.type = "button";
  prevBtn.setAttribute("aria-label", "previous screenshot");
  prevBtn.innerHTML = "&lsaquo;";

  var nextBtn = el("button", "carousel-btn");
  nextBtn.type = "button";
  nextBtn.setAttribute("aria-label", "next screenshot");
  nextBtn.innerHTML = "&rsaquo;";

  var fig = el("figure", "carousel-figure");
  var stage = el("div", "carousel-stage");
  var track = el("div", "carousel-track");
  var cap = el("figcaption", "carousel-cap");

  stage.appendChild(track);
  fig.appendChild(stage);
  fig.appendChild(cap);
  main.appendChild(prevBtn);
  main.appendChild(fig);
  main.appendChild(nextBtn);

  // thumbnails (they double as the dots)
  var thumbs = el("div", "carousel-thumbs");
  var thumbBtns = [];
  shots.forEach(function (shot, i) {
    var b = el("button", "carousel-thumb");
    b.type = "button";
    b.setAttribute("aria-label", "show " + shot.title);
    var im = el("img");
    im.src = shot.src;
    im.alt = "";
    im.draggable = false;
    b.appendChild(im);
    b.addEventListener("click", function () { goTo(i); });
    thumbs.appendChild(b);
    thumbBtns.push(b);
  });

  var count = el("p", "carousel-count");

  root.appendChild(main);
  root.appendChild(thumbs);
  root.appendChild(count);

  // slides: clone of the last one at the start, clone of the first at the end
  function makeSlide(shot, isClone) {
    var f = el("figure", "carousel-slide");
    var a = el("a");
    a.href = shot.src;
    a.tabIndex = isClone ? -1 : 0;
    var im = el("img");
    im.src = shot.src;
    im.alt = shot.title;
    im.draggable = false;
    a.appendChild(im);
    f.appendChild(a);
    if (isClone) f.setAttribute("aria-hidden", "true");
    return f;
  }

  track.appendChild(makeSlide(shots[n - 1], true));
  shots.forEach(function (shot) { track.appendChild(makeSlide(shot, false)); });
  track.appendChild(makeSlide(shots[0], true));

  var pos = 1; // 1..n are real slides, 0 and n+1 are the clones
  var busy = false;
  var timer = null;

  function realIndex() {
    return ((pos - 1) % n + n) % n;
  }

  function labels() {
    var i = realIndex();
    cap.textContent = shots[i].title;
    count.textContent = (i + 1) + " / " + n;
    cap.classList.remove("swap");
    void cap.offsetWidth;
    cap.classList.add("swap");
    thumbBtns.forEach(function (b, k) {
      if (k === i) {
        b.classList.add("active");
        b.setAttribute("aria-current", "true");
      } else {
        b.classList.remove("active");
        b.removeAttribute("aria-current");
      }
    });
  }

  function place(animate) {
    track.style.transition = (animate && !reduce) ? "" : "none";
    track.style.transform = "translateX(" + (-pos * 100) + "%)";
    labels();
  }

  function normalize() {
    if (pos === 0) {
      pos = n;
      place(false);
    } else if (pos === n + 1) {
      pos = 1;
      place(false);
    }
  }

  // jump to the end of a movement that is still running, so a new
  // click never gets ignored
  function settle() {
    if (!busy) return;
    normalize();
    track.style.transition = "none";
    track.style.transform = "translateX(" + (-pos * 100) + "%)";
    void track.offsetWidth;
    busy = false;
  }

  function step(dir) {
    settle();
    busy = true;
    pos += dir;
    place(true);
    if (reduce) {
      normalize();
      busy = false;
    }
  }

  function goTo(i) {
    settle();
    if (i + 1 === pos) return;
    busy = true;
    pos = i + 1;
    place(true);
    if (reduce) busy = false;
  }

  track.addEventListener("transitionend", function (e) {
    if (e.target !== track || e.propertyName !== "transform") return;
    normalize();
    busy = false;
  });

  prevBtn.addEventListener("click", function () { step(-1); });
  nextBtn.addEventListener("click", function () { step(1); });

  document.addEventListener("keydown", function (e) {
    if (e.key === "ArrowLeft") step(-1);
    else if (e.key === "ArrowRight") step(1);
  });

  // gentle autoplay; pauses on hover, focus and touch
  function start() {
    if (reduce) return;
    stop();
    timer = setInterval(function () {
      if (!document.hidden) step(1);
    }, 6000);
  }

  function stop() {
    if (timer) {
      clearInterval(timer);
      timer = null;
    }
  }

  root.addEventListener("mouseenter", stop);
  root.addEventListener("mouseleave", start);
  root.addEventListener("focusin", stop);
  root.addEventListener("focusout", start);
  root.addEventListener("touchstart", function () { stop(); }, { passive: true });

  place(false);
  start();
})();
