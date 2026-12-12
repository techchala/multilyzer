# Multi Spectrum Analyzer (VST3 — Windows + Linux)

একটি প্লাগিন, দুটি মোড:

* **Send** — যে ট্র্যাকের spectrum দেখতে চাও, তার FX চেইনের **শেষে** বসাও। অডিও অপরিবর্তিত পাস করে।
  ট্র্যাকের নাম ও রঙ হোস্ট (DAW) থেকে নেয়; হোস্ট না দিলে প্লাগিনেই নাম/রঙ বেছে নেওয়া যায়।
* **Analyzer** — যেকোনো একটি ট্র্যাকে (নতুন ফাঁকা ট্র্যাকেও চলবে) বসিয়ে মোড "Analyzer" করো।
  সব Send ট্র্যাকের spectrum নিজ নিজ রঙে একই উইন্ডোতে দেখা যাবে।
  ডানদিকের লিস্টে ট্র্যাকের নামে ক্লিক করলে সেই কার্ভ লুকানো/দেখানো যায়।

অডিও ভাগাভাগি হয় অপারেটিং সিস্টেমের shared memory দিয়ে, তাই আলাদা রাউটিং লাগে না।

## বানানোর সবচেয়ে সহজ উপায় (GitHub Actions — নিজের পিসিতে কিছু ইনস্টল না করে)
1. GitHub-এ একটি নতুন repository বানিয়ে এই ফোল্ডারের সব ফাইল (`.github` ফোল্ডারসহ) আপলোড করো।
2. Actions ট্যাবে "Build VST3" চলবে (১০–২০ মিনিট)। শেষ হলে নিচের Artifacts থেকে
   `MultiSpectrum-Windows-VST3` ও `MultiSpectrum-Linux-VST3` ডাউনলোড করো।
3. `.vst3` ফোল্ডারটি কপি করো:
   * Windows: `C:\Program Files\Common Files\VST3\`
   * Linux: `~/.vst3/`
4. DAW-এ প্লাগিন রিস্ক্যান করো।

## নিজের পিসিতে বানানো
Windows: Visual Studio 2022 (C++ workload) + CMake। Linux: `build-essential cmake git` এবং
`libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev`।

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

ফল: `build/MultiSpectrum_artefacts/Release/VST3/` (Linux-এ `.../VST3/`)।

## নোট
* Send-মোড ট্র্যাকের (L+R)/2 মনো কপি পাঠায়; স্পেকট্রাম 20 Hz–20 kHz, লগ স্কেল, Hann window FFT।
* Slope (0/3/4.5/6 dB/oct), FFT size (2048–16384), Decay কন্ট্রোল Analyzer-এ আছে।
* Send প্লাগিন সাধারণত ফেডারের আগে চলে, তাই ফেডার/পোস্ট-ফেডার লেভেল spectrum-এ ধরা পড়বে না।
* সর্বোচ্চ ৩২টি ট্র্যাক। DAW বন্ধ/পজ থাকলে ১.৫ সেকেন্ড পরে ট্র্যাক লিস্ট থেকে সরে যায়।
* `Tests/core_test.cpp`: JUCE ছাড়াই shared memory + FFT পরীক্ষা (Linux: `cmake -DMSA_TESTS=ON`)।
* JUCE-এর লাইসেন্স: ব্যক্তিগত/GPLv3 ব্যবহারে চলে; বিক্রি বা ক্লোজড-সোর্স বিলির জন্য JUCE-এর কমার্শিয়াল লাইসেন্স লাগে।
