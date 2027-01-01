import { run } from './chrome.mjs';
import { scene } from './scene.mjs';
import { courier, microphone } from './audio.mjs';
import { gamepad, pickup } from './gamepad.mjs';

await run(scene, courier, pickup, gamepad, microphone);
