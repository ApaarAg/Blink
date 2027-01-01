import { auto, generate } from "./vendor/ui-generation.js";

async function start() {
  if (document.fonts?.ready) {
    await document.fonts.ready;
  }

  const headline = document.querySelector(".hero h1");
  const rule = document.querySelector(".hero .hero-rule");

  if (headline) {
    generate(headline, {
      variant: "text",
      duration: 2100,
      fade: 110,
      fadeDelay: 120,
      fadeStagger: 75,
    });
  }

  if (rule) {
    generate(rule, {
      variant: "small-text",
      duration: 1800,
      delay: 380,
      fadeBy: "gradient",
    });
  }

  // Wait for screenshot decoding before wiring scroll-triggered reveals.
  const imgs = [...document.querySelectorAll("[data-t-generate] img")];
  await Promise.allSettled(imgs.map((img) => img.decode?.()));

  auto();
}

start();
