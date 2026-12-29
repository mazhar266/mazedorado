-- Localized text is always ordered Bangla, English. All coordinates are X, Z.
return {
    dialogue = {
    rafiq1 = { "বর্ষায় আমাদের উঠোন পর্যন্ত নৌকা আসত।\nএকাত্তরের সেই বর্ষায় আমরা ঘরে ফিরতে পারিনি।", "In the rains, boats came right up to our courtyard.\nThat monsoon of ’71, we couldn’t go home." },
    rafiq2 = { "আমিনা আপা, আমি রফিক।\nঘাটে নৌকা আছে। সবাই কি স্কুলে পৌঁছেছে?", "Amina, it’s Rafiq. There’s a boat at the landing.\nHas everyone made it to the school?" },
    rafiq3 = { "খাতাটা পেয়েছি।\nনামের পাশে ছোট ছোট দাগ। কয়েকটা ঘর এখনও ফাঁকা।", "Found it. Little marks beside the names.\nA few boxes are still empty." },
    rafiq4 = { "আমি ধানখেতের পথ ধরে যাচ্ছি।\nসবাইকে নিয়ে স্কুলে ফিরব।", "I’ll take the path through the rice fields.\nI’ll bring everyone back to the school." },
    rafiq5 = { "ওষুধ আর খাতা দুটোই আছে।\nএবার আমাদের ঘাটে যাওয়ার সময় হয়েছে।", "I’ve got the medicine and the register.\nIt’s time to go down to the landing." },
    rafiq6 = { "নৌকাটা যখন ছাড়ল, আপা আবার নাম ডাকলেন।\nএবার সবাই সাড়া দিল।", "As we cast off, Amina called the roll again.\nThis time, everyone answered." },
    amina1 = { "রফিক, হাজিরা খাতাটা স্কুলের ভেতরে আছে।\nওটা নিয়ে এসো।", "Rafiq, the attendance register is inside the school.\nBring it to me." },
    amina2 = { "তিন বাড়ির লোক এখনও আসেনি।\nপ্রথমে পুবের ধানখেতে খোঁজ নাও।", "Three households are missing.\nTry the rice fields to the east first." },
    amina3 = { "পুকুরপাড়ে সেবাকেন্দ্র থেকে ওষুধ নিয়ে এসো।\nসেখানে কয়েকজন অপেক্ষা করছে।", "Fetch the medicine from the clinic by the pond.\nThere are people waiting there." },
    amina4 = { "বাজারের ওপাশে রেললাইনের কাছে শেষ বাড়িটা।\nওদের একা ফেলে আসা যাবে না।", "The last house is by the railway, past the market.\nWe can’t leave them behind." },
    amina5 = { "ঘাটে আলো জ্বাললে মাঝি বুঝবে আমরা এসেছি।\nসবাই একসঙ্গে যাব।", "Light the lamp at the landing. The boatman will know\nwe’re here. We’ll go together." },
    amina6 = { "এই খাতাটা যত্ন করে রেখো।\nএকদিন আবার এই স্কুলেই নাম ডাকব।", "Take care of this register.\nOne day we’ll call the roll in this school again." },
    },
    checkpoints = {
        { 1, 0,36,0, "হাজিরা খাতা","The register" },
        { 4, 0,10,-90, "ধানখেত","The rice fields" },
        { 6, 0,10,90, "পুকুরপাড়","The pond" },
        { 8, 0,10,90, "হাট","Market road" },
        { 9,-90,-140,-90, "রেলসেতু","Rail bridge" },
        { 10,84,-140,-90, "ফেরার পথ","The way back" },
        { 11,0,10,180, "শেষ নৌকা","The last ferry" }
    },
    -- A patrol's endpoints, a refuge and a fallback point.
    patrols = {
        [4]  = {{52,9,65,11,57,14,65,23},{70,11,61,9,68,6,74,19}},
        [6]  = {{-79,-55,-64,-54,-80,-58,-80,-45},{-71,-56,-81,-54,-70,-52,-68,-46}},
        [8]  = {{-89,-100,-91,-123,-93,-105,-98,-114},{-91,-126,-89,-116,-87,-119,-80,-122},
                {-90,-132,-90,-125,-93,-133,-99,-134}},
        [9]  = {{37,-139,55,-141,55,-143,46,-132},{62,-140,51,-141,68,-137,59,-130}},
        [10] = {{94,-82,93,-65,91,-86,85,-75},{94,-60,95,-75,97,-61,103,-54}}
    },
    beats = {
        { title={"আমিনার সঙ্গে কথা বলুন","Speak with Amina"}, action={"কথা বলুন","Talk"}, path={{0,10}}, lines={"rafiq2","amina1"} },
        { title={"স্কুলের ভেতর থেকে খাতা নিন","Find the register inside"}, action={"খাতা নিন","Take register"}, path={{0,1.72}}, lines={"rafiq3"} },
        { title={"আমিনাকে খাতা দেখান","Show Amina the register"}, action={"নাম মিলিয়ে নিন","Check the names"}, path={{0,10}}, lines={"amina2","rafiq4"} },
        { title={"পুবের ধানখেতে খুঁজুন","Search the eastern fields"}, action={"পরিবারকে ডাকুন","Call the family"}, path={{46,10},{94,10}} },
        { title={"পরিবারকে স্কুলে পৌঁছে দিন","Escort the family to school"}, action={"হাজিরা নিন","Mark them present"}, path={{50,10},{0,10}}, escort=1, lines={"amina3"} },
        { title={"পুকুরপাড়ের ওষুধ নিয়ে আসুন","Collect the clinic supplies"}, action={"ওষুধ নিন","Take supplies"}, path={{-45,10},{-45,-55},{-87,-56.5}} },
        { title={"সেবাকর্মীদের স্কুলে নিয়ে চলুন","Lead the medics to school"}, action={"ওষুধ দিন","Deliver medicine"}, path={{-45,-55},{-45,10},{0,10}}, escort=2, lines={"amina4"} },
        { title={"হাটের পথ নিরাপদ করুন","Secure the market route"}, action={"সেতুর পথ দেখুন","Check the crossing"}, path={{-45,10},{-45,-55},{-97.5,-55},{-97.5,-73},{-90,-81},{-90,-140}} },
        { title={"রেলসেতু পেরিয়ে খুঁজুন","Search beyond the rail bridge"}, action={"পরিবারকে ডাকুন","Gather the family"}, path={{0,-140},{84,-140}} },
        { title={"শেষ পরিবারকে স্কুলে আনুন","Bring the last family home"}, action={"হাজিরা নিন","Finish the roll call"}, path={{94,-140},{94,-76},{94,10},{0,10}}, escort=3, lines={"rafiq5","amina5"} },
        { title={"ঘাটে আলো জ্বালান","Light the lamp at the landing"}, action={"আলো জ্বালান","Light the lamp"}, path={{0,32},{0,55}}, escort=4 }
    }
}
