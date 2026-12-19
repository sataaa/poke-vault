// Tests of the 7z unpacker (platform/Unpack.cpp, on the LZMA SDK's decoder) with small archives
// made by 7-Zip's 7zr.exe and kept here as hex: every coder chain the pinned archives use
// (LZMA2; LZMA2 with the x86 filter; LZMA, LZMA and LZMA2 into BCJ2), each also with buffers of
// a few bytes, so every buffer fills and refills many times. Then the unsafe paths, damaged and
// cut archives, an unknown method, cancel and the time limit. Included by test_main.cpp.
#pragma once

#include "platform/Sha256.hpp"
#include "platform/Unpack.hpp"

namespace unpack_tests {

// Top/readme.txt, Top/cores/a.dll, Top/cores/b.dll, Top/sub/deep/c.txt, the empty Top/empty.txt
// and the empty folder Top/emptydir, in one solid LZMA2 block (7zr a -m0=LZMA2 -ms=on).
const char* const kTree =
    "377abcaf271c0004fef8b864b2090000000000002300000000000000f01f29f6e0576808ce5d0020e80cb7ffe0ff5c39"
    "3cd03e90d711f3f98c0690ed4f2796e78aa232e4c3bb410e71fd89f7cee7900f444d871fb2c4fcba1b4281898de66b98"
    "e6b283d584d3ccf8a46f1d5db7f7336e71243ad68117fecf19f10cf3cd0ee9370270bebe4ad4a1b10c1ca3a442bc9125"
    "9fab9c315193819da1e0a75155143eb1070072f9a6cb395643e2e6526a58e1d73dfdf1b5dc0a63995dd18cae95d8cea7"
    "93e094c740bed46aaadfa9307fd3006e321b28a77a9cd9089d3fc5c3e5798e3448eaba96b07875d92cb662ee7efd05f1"
    "b586bd42363a1cea64e7bbc8e1e2274bb09de7a4e610055cac7326679f109e07daafd959d5f79d34c085be679ad97a61"
    "1358d3e431da7051c71fb4803486a75718f708547186fb26ad6c2339886bf14f5e05abe235e5c8bbb10fb03b28a7fc02"
    "e38642104122d7099da5ce2e5d015d4eb67ecb6fc50cbdc5c6a5f4333b1f688786aca686131fc84a1e2eccb83dbf35ea"
    "5085e5fa6598d4db26df2542c7b7a329b667dfe9b87abbad61e45daa9125a6f4e26b38d5e61098b80e415c75eaa40637"
    "5f025a2c4e4d4451920d10360353739334b98297985e7b6886020df3a41c465a7174d7e7cbc3bdd3b0e3f68119b2ef2e"
    "b6b1a331dea0488b0803d17b34e4fbab09ea2953c6be18ebb8ea16c768b65b2891da65ab675c0723de52c1cd0149de35"
    "166c835e2cd914705340b5162b5a460d637a47d0101b560fda1d2b1a1b6e58014e9507fe601f3eaa6e1274e150cfdc83"
    "ff4bce5b5f3ad80802d4de947263cf3ed330a4d7d29f47148fcdb65e6bdf71f2bb30e3a4ecbffcbeadd2fae60a8bf852"
    "ce08577737364c11254939ab5745e61369981c2143ed2fbe8ab59e363ec1fab16fe9f946ea4ac65cb1ea288582191fcd"
    "b238f86ce6635283638eff830eb16029720e07cd84b84a4d4202b781c460d0b623ef66e6cb0819ed9dce5efea003d54d"
    "2fb50f6698255f83b70eedecdce10742864bcc896b5d90d00b5d339f558adca4a5b735e46038c0f3b549194031b1b58e"
    "60c247c63fbac5b3593585efb509cc01f550bdac060d1c2a65581cf7eb0eb5a145c35c6fb41850d8c00388247c63ba90"
    "fbf909eed18122e2c475dace27de559411097b8c986cc5adbba1fb6511243be3291f9f569df8142ba6e227d29514e8fd"
    "313fd2a0646994ecacc2af5a52a6fe4793ea5b873fb6d31aef5bfb08744b1c489937b71169261f8de11dd14cbd842a3f"
    "325251cc9159c3a2b4a36ca657d889eec6208be0a5443aba3f9a4b08c1643790ef0eccce09e78a9d0a7f3bbd295cb743"
    "6b1d54c7f52ee1098031990e41edd3b031a5f49bddc941b581f5fa41678fc9265f9b969e336cb68aa043a99d44af474e"
    "60f03386dbaf025c1d6ce68567f5471015a830cd4d2ede1155301fcf37ca9cfa4b8f4e370242b567b779c4d274b6485b"
    "0fee7ea9c7687bf4a4089d6763d91db27c76d1e18172d457c8d6ac6c02e5703053042af2a2356b43a3bf17682053d37e"
    "71daf30121725c77010e8dbe0d9c070741041dc0ba5fd282b4b07ea377b0b079d5d2c0ed334fe46d4dbfc00d46e08168"
    "9bba1ebf47f96729f5bee83d42b17d5187ea45b4fc12c2fa7bb9909182b3f215c5e4d8981bf9f556e9bec4360ef15e62"
    "4cdf8f7216a33de51f8abe6009766bf8ada1468c8e391a62314bced83d4c69dc735733312762dee34d500af4741faa1a"
    "73b6faf82fb75bd06a4fbe8fab0dfc51a3b284ddb108ce366dc114c7a519ad517e906d8c4241d3cba8b75a02ef27bfd0"
    "b8706cbcc1084510d87e939383bf53d95310ab2e7d77c759f0a1b5624f05fbabbbd775b8cbc0bedfc1e4d1f2c3afc5fa"
    "0ffc90b51bcd6b9a7e045e95fa84ea2c97c57823ba3663e9a0de93a4b96b3979718e45df1c5bd8d7d7b2d76cdd4f5909"
    "8ade1e16b1ff4d3d4d17bfd0303e2bed1c7ec9f63976254cef00711b61f709ab287758837a0f90ba4ab4b9d0fef61400"
    "724f4928cc9b59bd65168a0d32e2839cc728733e402f9a6413d28b2ff24f33e945b27b9aadca46a42ba8846c4d7c2959"
    "3fd5381da1c914794318184d8773d0868cfd09f5ad46914960919e732cdde3f1275d9237cbd0b2c9f2f7640c7c82ca9c"
    "71145fbfd7f47c6fb4f66c0376807ea7ff87dbf0ecd035f2ee413e14c77b35b8f38b413dcd886bca48eca2ce864d14bb"
    "7427350a5835f351368f9068e209bc2b7ba603dfa6e16244f5bfac6ce5cacbf5ddb4bf8bdec866adc149bc87d9792cfe"
    "ddf2d8492e1224e62a81c9c08ef8a1ddb74490f394898f70dfaf0cfc33e773a31dd87dc80903ecfda6dfd916a856e2d2"
    "f890352986377286e4ff8e56c6d782bc64e2ed70f19d65374de3817bd691d153aab18b939a3a7d98f6f171bd36bc0136"
    "05911a7ce0c79fe497d32128c0a46ae9d8c63b1dede8c78febb1d1ff3b2c406808cdab90fa44266f218ce05cb2813a27"
    "dad37a329f603bcc0f0de25b00f058bece2293f2798a78cc3004094c733858cc9f6683aaa79283bed622ccc7c4e93598"
    "86b581956123d2bc711d495ce20c34f4b052c84adf84096e93feb8536473b67732d60caf1bfb3677bc0484b291a35495"
    "a1e0c44e16e13c4aedf2665b94d9deded8c8048b1957592b1ccc18450e772abae9a4f639ace1b210b161e6a86b71cace"
    "0fa6a62a3ae0f8aa4a4358e4add1bfd8e921b6ab990c1732e3386a6f4f73dd5d50433a4c7e8788882fac881dcb488c02"
    "0a336458fb55ab0d23cfbaa878df812bbdecf29777dedefa809f213ab19130d4e5fe4498c661d0982b152352af120cae"
    "34bb6721e326c3ae432634ea8f0bd5b0a48baaa9dd3e77b5f55e997d36134cde15a21b20deb00181f0aa88f5da14998c"
    "3919189078c45513f5e2eda9f741e8b27197224edd9198127aa16e1f2f46a80e0642aa9f8d0fd12324ae9d3db1b9aaff"
    "01371ab89724ebc4d6a00b239709f1103be8dfab561008299e3022351d5876ca1de8ab2d77d92bee9d53b94805ce5907"
    "78a3f127535d00588cc06dbf0ccf4230eb6fa030cf3038078ad48eea0f325b82fcb2b684a66de56342c08a700c5a8e71"
    "d4aa704af30bab32f49f2ee3b506c5d64d5109b5c8642954b6c9873cc9dec04943c6675270e8bf1202abcf4bcfa8a02e"
    "8c5374e07fd3c7e2393306f372a0ba75983c4d6077333adbc6588c04dc73b5598e41370000000000813307ae0fd58993"
    "4e9724d3feb37016b15cb7a80586c6f850e2bbfb215b48eaa6df1f0cb6fb990dcf4c651d2131ccd301a0a012feeb1277"
    "4c699e4ef1eb725304c6c0425e3cba7e01081493ccb34e11b3b010cbbc0ebb465b2d768536a25ef56f2b7ac946154dc5"
    "69e21caef6bcd969cada4a2df5f68773f4e60159d5f2819bbb8a574306ea93bb818a8f7fd0241e55428c9d0379850945"
    "192018647d813778a37b82feb7a098cd601de024e9e71c7635cdaa6b7584b153990926e083806b7f4e9a2092626bb996"
    "60a37c9217abfbd2b7470fef40b9d3ece000170688d6010980dc00070b01000123030101055d001000000c81d60a01e8"
    "c1f2a00000";

// Top/prog.dll (x86-like code) and Top/notes.txt through BCJ2 with LZMA, LZMA and LZMA2, as
// RetroArch's archives are (7zr a -mx9 -mf=BCJ2).
const char* const kBcj2 =
    "377abcaf271c000442053b25d80700000000000023000000000000003a9112ebe0281d07005d00371bcaea255e7fa7fe"
    "127f5b5d61d26cc17805ce747dfc3fa837b771938c9c67080c8232405f107c310889477ee1b0c2f2c8b518b78d6dfcbf"
    "fb7ab8181ef428130f6579f0cd46aeaca4c8a9ccbe1501e262e2ce2338c15f40967eca911bd91e43ee4d14dd601804fd"
    "45063a9f079b7282919d719995bd79b957a9ae2f61442ed2977dfed060e8eacd2118abff9c89af99cda475450683e300"
    "ae7bfd13049cb8ad672968cdeef3d0a556285435dcf625b4976eab799381ebfb77b73729df32a48951616f0c3160b417"
    "f93285ef79bd688e0ccda6fa9967a72ee647f06026c7ca2dcb905943e4e4725ebd26fb89a867ca53dbe8e509a0cb2b45"
    "f761fed14c2cae772e35cbe9d5534a9cb86057f5881023199683e3ef2d964a4f4caa83f6344e36eb2e102af19ae4feec"
    "4138efcf110be7b7737f9a2a80b8f68e30b1fbd610576060c771c20bf4c99e445eba9a32a9bd41fbeead928e236d5397"
    "a2e8ba4b29bcb57823689e1d749a8492398645a0a1b9ae62433c7359e6117abf9fa1e94e6d01344a59605776af807be9"
    "78422cb622481d50548a26c5eb634b40867131fbf6cf97c9e83fa6f4d5878b65d83b38f5637c3edae00026dd8a138057"
    "6017337f086e0cd11d1b137763f98fd88cc3bf82c547e1d2ac2ddf01c1af2cb9c987cfc18ae79e4384fbf41bc11b342c"
    "316dea095c63cfaf9b5a56defd2e95c898ad8004aa1d7cf43d395eeb1635faffb6363db67cf9598c5bd29bf1b0235cf4"
    "03dbced61a230692762cb1fd5f1d151eb7a7d057cb5834ac9e58ad2e40c1f4d510be372bdf5cadca53e03e0492872fed"
    "9015ee50dd3cca97efe0ef6950daf9dc4a91ecb51bd0c7f5986f6ca29ed33d96c2d1ccc25d2d244360ca800860044dcc"
    "dd992e9747539eb4d7ab728ec95a7a37cc731fda58dc891128463c4edfc43cda8bd257ede57ac498b6d4689911f37d90"
    "87d00a90f9c75450eeb8cc106caf40ec7a2d6ef15bbf52579190d5661ce4e644d273acd77e754e2c3d9dcd9ff0e78159"
    "8f672e4dc7b546a36315ffc09381d91256a1866c5ff0e1e9030429079ce6aa4f33387faba33d66056905f02218d4e407"
    "f9e2b66aad237d081598cdf0ca054791380e102a2875a54b6a295ef46b2588d99bbccb4757d5074ed01a378ad32f3d84"
    "9ad8619f2faf508d464ce0221c1ebea423f279fc81448e615d625b9836cba1c8fde2789d7cd19b6ad944e60e7a32fc24"
    "5d1d24316f706e8216feef6e3b98ee8c3de7be443e01da79a2f9c1e522ecd2d178c96d8bd73e81997334d5e42596dc39"
    "f2a6669f9e1bfbb4ae3264a61add0780622ebf787d829fdc8de0f4cbf1f90afaa6828b0697fb90f80e2ee40965478539"
    "f89a4310fdf76c9ddfb90c2083efe4135818bbaf491d3ff80f583dc97140aa616b2f56f8c6e804ee3ade48e92cfaf718"
    "6343f3283ce90367e6c5e28dc1029305ee33e394448146d07f9218e41f907dd2198102e199f9245ef9db9937bb3bacd6"
    "4851917e7e9b4b74da83f4c216d58b68b08327362daa72fffb880f9d1b7bc6a0aeba53e64d2fbf9a270cb7f3657aac17"
    "604df544f62fcbc621477a61d5ec559c18a2e2d031f595144f74ac970964741ec5e759fcef935a20140a6ae6a5ed64d7"
    "8dfa2304e202a68fd65b2ab41324a4deab4fb19f5240c848fc33723042e171ceedb1ec85176133b42232beb23c7f8f1c"
    "cf4f59c792b91cf991d6473ec64b00fe6b8c030ac39dee0bde2d46734a28aa1318f0641dc1edee8bfb9a8a8128cb45fd"
    "065f5863a44bd0720904c8173245c5a2ad82bd3c0f37bc64da65e1fdabeb7cd68b17df3d65d110d6df75dcf3062e9ce7"
    "2df50abf5683f1b4f4983f1430e6300ba553a1a83749014d0df5595da12de30e4d01db659765f1db82df9c07612d2998"
    "f3946d4b64b1e792e03c1d9741f4e07a551571498359b51587a7c756bd7047ecad53373d4b74f831dec40d45500ea412"
    "26fe8a8debd44e422d81fdfe4cfdced47353220029c01f33d60dc7340ed4e4be89cab43365b77ad2a95d61cb06bba342"
    "e49bc11475bacba3a2f8fc41463d1843c241533ad57e2e89defa90c3c0ba406efdb77d32ea883d89849040bff6b2595e"
    "36063885c9ad960d6b0ed1ddc70960c37757baa3a60c3e216e637f11c9e9b4e411d27e1cad66d894c7971450d2def853"
    "10973d4900361ecc018882ab6d326258dd832c4202bdbde88a21c2f1ba69da1fbc6efbd2d3072e92273b7a4ed587a570"
    "0017051add59c1028f85de19fdae040b4df06107bdae38f3ac78e8975eb225f5e8f516b60db3e8af4159bdd2af4024f6"
    "de5019a370b613929cbe0fb0251d15bccbd33d4238fd96622d887569feafa6fff8cd583fa28078499a173efba32bca6f"
    "5f8bb259ef97ea0cd0f02a7ad8199ce4ee57bfa0b9a73568756ef7cefa12ee613082a5d7a61ea26b2e79b3522bf2c612"
    "fe3115a5bd861d80b11298d479fb25ef62e062380891f5bd472f10fd210e85fddba8d257ae6db0da42da7f35f02d5f3d"
    "abb8fecbc4310000004947744f7778de1afcbb78d3ff2a970af4baa6dc4e86fc000000000000000060840369cbf077ff"
    "ffa410a6244b899323ecc8000000813307ae6dc5baf27ab709ec5def45f6d77ed02b73c77acb93fbcf78c33d2e79115c"
    "155e50763a64980514b66e5669b76a8891bcffbff369a61b5f3e3c07ad485f87100829cdd4199764d14d2cbb25fec3f0"
    "3529a5724fd656a0b32bac5e350089a7bacb23bed6970e5a19a1a9597db14163f479b7827f9ba47bd59c30fba39704b1"
    "9a43bb65220e2dd390d5d8dbb5d0ac24270daea705eccc3a1706873c0109809c00070b01000123030101055d00100000"
    "0c80d20a01acd4fa400000";

// Top/prog.exe through the x86 filter and LZMA2, as Dolphin's archive is (7zr a -m0=LZMA2 -mf=BCJ).
const char* const kBcj =
    "377abcaf271c0004528c2fb211040000000000002100000000000000bd1c8ca6e0232703a65d002aa2d98e80010779f7"
    "a80b2a4b4e9fff9b0aebcbec237c06b50ef9cd76d76267c7fa5f2efbde1625a4c9415120c88c7e920b13282fd1d5bfd2"
    "7aa0cfdac8324972f88e9b907005fe216e6467cb20f0716b9ca963450ecd18def1b4f3a2293168c4e180f5a22d833236"
    "a411cd5a789aec4d169cdaadb64cefb1447ada8ba0bae24fe3a48f907975510ccdeb687c44724ce1e2e8376f8c688b6f"
    "1e90741616117bbc3ef8d20f1c58c9e4bc095af9ef9ab78bca6f8cff044c180881d3d3f4050f15519cb049a86dd3cc8d"
    "a1a44592605b7aa9367148b753830045c33d75789d7bbf5a2e2053bdaa3bb61efcc614818eddb93e8d1446bcfad181f0"
    "076ff98d6502f1ff983747ad144fd8c9d21d52fa9834ec86e300b104e4841ab3d80cfbe6d6495a4fa1986f6fe4975e18"
    "de96bdcd460bc4fb0c3e5e84464c95d8697e3b511faf4219f9a9f90ca62ff6af14e71d93426babc77a5e471d9d57f6be"
    "a1f01522c5a8aea4020441c236c814bcd409cb0e3970f0432a7ed79d5c0a21bcca8988b61e6b204e8720a2d3a5ec5c41"
    "6b8a2ae7e14a9926d5a8f1790b416bf3500ef0fdc765c4ccd4aa80975e2cc1eb8038b8fbdecd9feffe7ebd170edf9088"
    "194f9475fb8cca1b675ad608c89a2d15cfac6f0ad40b05f096ae800498d4aaf756281788b3d4b0158ac09f05fb8819c3"
    "7cf6cf6dd0ea38e9c4872796d2342e0b09337be15ec96e3d4dc55853994ff175cf80560b16a868c61dae62de5b953525"
    "a75e805cfa765e773060059c590e8eb02a0aece5f1f67bed56d485e2223538a6a0858db0943b8d6e800b1b07a99dc4e8"
    "86638bfa85e069e1159cf53b83f8b9c4e9c38fe164a71e874fee06927d72245be3fa32172c09035d5eb36c828a0e9bb5"
    "c08b9b0cfe994c7dd2821270b2e8224f5ef45d405b031aea3fdf78f4ccf28bc17f707ea6a07d193932f32b11c49cbc94"
    "8a7fe259f49bc0fc4849e5f92049b06a0b4521646ad190c1025e750ddff451c672f62546321bfe181fb0b85289baabcd"
    "6bf9d5eee0e39b149d90fec72a3fef6b3877a38fd4ba28ddcbb864596c497dc10dc90344d4bd606fae91e3d95bad04aa"
    "2f54c0e3e414c0f0abc965a4a8cae51ce98eb80366cd801b9c6deed10b92e1a9e216e11a9d5fa89df3fd414df4bcac2b"
    "2e4eebe87227980319af09a83a76b589d3b031a39fca465293bafdace0cae105ee25977d4022949d739f13f5c60e689e"
    "aeac70898a033841a78f5a024fe71c70f2702f8ac845c006f4716496abbbcd76a8a35c8d4ab8c4c95328c01ec22315d2"
    "6423478a2c212060027b9f7c00000000813307ae0fd551ade49724d1cfe3f764cdc15cd150177c10416f2b97df1aa0f5"
    "55d379eb48419d2cef47b4e8a834d001036d043f0c6e9447ea96e329d25bf38f664ecaf3f514e6af753edc37f05501fe"
    "22aaefaf5401133ed3a7086d0f4c8a0000170683ae01096300070b01000123030101055d001000000c760a01542a30ef"
    "0000";

// Top/evil_name.txt ("evil\n") stored as it is, with a header that is not packed either
// (7zr a -m0=Copy -mhc=off), so a test can put another name of the same length in its place.
const char* const kPlain =
    "377abcaf271c0004d134e4f105000000000000007e000000000000006df0f7a66576696c0a0104060001090500070b01"
    "000101000c0500080a017acd3fb7000005020e0180190b0000000000000000000000112d0054006f007000000054006f"
    "0070002f006500760069006c005f006e0061006d0065002e00740078007400000014120100f9f61808558fdd01346c19"
    "08558fdd01150a010010000000200000000000";

// The same file through the Delta filter, a method the unpacker leaves out.
const char* const kDelta =
    "377abcaf271c000462b09bfd71000000000000002000000000000000241193380100046576696ca5000000813307ae0f"
    "e0ec7263624be6ec68c03a85e2861ae609b949a708d97db25ba78849e296a5c43a591bcaf59d8d634e33c99526811b9a"
    "d59b98d84f9f3230738d9ad019646fc7f6055c01ec2b4081fe8100dd4e68753a858bacec94976f13035f00bc80de7094"
    "0017060901096800070b01000123030101055d001000000c7e0a0197b5c5140000";

constexpr size_t kPlainName = 93; // where "Top/evil_name.txt" (UTF-16) starts in kPlain

std::vector<uint8_t> bytes(const char* hex) {
    std::vector<uint8_t> out;
    auto nib = [](char c) { return (uint8_t)(c <= '9' ? c - '0' : c - 'a' + 10); };
    for (const char* p = hex; p[0] && p[1]; p += 2) out.push_back((uint8_t)(nib(p[0]) << 4 | nib(p[1])));
    return out;
}

fs::path put(const fs::path& dir, const char* name, const std::vector<uint8_t>& b) {
    const fs::path p = dir / name;
    std::ofstream f(p, std::ios::binary);
    f.write((const char*)b.data(), (std::streamsize)b.size());
    return p;
}

uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

// kPlain with another 17-character name, its two header CRCs set again.
std::vector<uint8_t> plain_named(const std::string& name) {
    std::vector<uint8_t> b = bytes(kPlain);
    for (size_t i = 0; i < 17; i++) {
        b[kPlainName + 2 * i] = (uint8_t)name[i];
        b[kPlainName + 2 * i + 1] = 0;
    }
    uint64_t off = 0, size = 0;
    for (int i = 7; i >= 0; i--) off = off << 8 | b[12 + i];
    for (int i = 7; i >= 0; i--) size = size << 8 | b[20 + i];
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++) b[at + i] = (uint8_t)(v >> (8 * i));
    };
    put32(28, crc32(b.data() + 32 + off, (size_t)size));
    put32(8, crc32(b.data() + 12, 20));
    return b;
}

bool empty_dir(const fs::path& d) {
    std::error_code ec;
    return fs::is_directory(d, ec) && fs::directory_iterator(d, ec) == fs::directory_iterator();
}

platform::UnpackOutcome unpack(const fs::path& archive, const fs::path& dest, int strip, const std::vector<std::string>& members = {}) {
    std::error_code ec;
    fs::remove_all(dest, ec);
    fs::create_directories(dest, ec);
    std::atomic<bool> cancel{false};
    return platform::unpack_archive(archive, dest, strip, members, cancel);
}

static void test_tree() {
    const fs::path dir = fresh_dir("unpack-tree");
    const fs::path a = put(dir, "tree.7z", bytes(kTree));
    for (size_t buf : {size_t(1) << 20, size_t(16), size_t(37)}) {
        platform::set_unpack_buffer_size(buf);
        const fs::path out = dir / "out";
        auto u = unpack(a, out, 1);
        CHECK_MSG(u.ok, u.detail);
        CHECK(platform::sha256_file(out / "readme.txt") == "26972ec7a95df0320cf39c4d93ff3784a1282301e6121903cc2b05fef7f89ba1");
        CHECK(platform::read_text(out / "cores/a.dll") == "AAA");
        CHECK(platform::sha256_file(out / "cores/b.dll") == "19f2a4b976c8390457042c54cbaa196fe13b2747caddd9f160754a63029b8ac8");
        CHECK(platform::read_text(out / "sub/deep/c.txt") == "deep file\n");
        std::error_code ec;
        CHECK(fs::is_regular_file(out / "empty.txt", ec) && fs::file_size(out / "empty.txt", ec) == 0);
        CHECK(empty_dir(out / "emptydir"));
    }
    platform::set_unpack_buffer_size(0);
    // Nothing stripped: the top folder stays.
    auto u = unpack(a, dir / "whole", 0);
    CHECK(u.ok && platform::read_text(dir / "whole/Top/cores/a.dll") == "AAA");
    // Only the members asked for: a file, and a folder with what is in it.
    u = unpack(a, dir / "some", 1, {"Top/cores/b.dll", "Top/sub"});
    CHECK_MSG(u.ok, u.detail);
    CHECK(fs::exists(dir / "some/cores/b.dll") && fs::exists(dir / "some/sub/deep/c.txt"));
    CHECK(!fs::exists(dir / "some/cores/a.dll") && !fs::exists(dir / "some/readme.txt") && !fs::exists(dir / "some/empty.txt"));
    // A member the archive does not hold fails it, and nothing is written.
    u = unpack(a, dir / "missing", 1, {"Top/cores/b.dll", "Top/cores/c.dll"});
    CHECK(!u.ok && !u.cancelled && u.detail.find("Top/cores/c.dll: not in the archive") != std::string::npos);
    CHECK(empty_dir(dir / "missing"));
}

static void test_filters() {
    const fs::path dir = fresh_dir("unpack-filters");
    const fs::path bcj2 = put(dir, "bcj2.7z", bytes(kBcj2));
    const fs::path bcj = put(dir, "bcj.7z", bytes(kBcj));
    for (size_t buf : {size_t(1) << 20, size_t(16), size_t(23), size_t(4096)}) {
        platform::set_unpack_buffer_size(buf);
        auto u = unpack(bcj2, dir / "bcj2", 1);
        CHECK_MSG(u.ok, u.detail + " (buffer " + std::to_string(buf) + ")");
        CHECK(platform::sha256_file(dir / "bcj2/prog.dll") == "a641bdd84f3a19231a78bc275a2212fc8c7596d31855908f37e9dedf6e4eb98c");
        CHECK(platform::sha256_file(dir / "bcj2/notes.txt") == "35be1ac775027677c37d406f37b1a8aef3ab1650985dce4858f7598b5c83fe06");
        u = unpack(bcj, dir / "bcj", 1);
        CHECK_MSG(u.ok, u.detail + " (buffer " + std::to_string(buf) + ")");
        CHECK(platform::sha256_file(dir / "bcj/prog.exe") == "d0dc4ca1720dd7523e72179d6c577dea1e65d66f8924e2f934fe7ec781f98609");
    }
    platform::set_unpack_buffer_size(0);
    // Only the first file of the block: decoding stops after it.
    auto u = unpack(bcj2, dir / "first", 1, {"Top/notes.txt"});
    CHECK_MSG(u.ok, u.detail);
    CHECK(fs::exists(dir / "first/notes.txt") && !fs::exists(dir / "first/prog.dll"));
    // Stored as it is (the Copy method).
    u = unpack(put(dir, "plain.7z", bytes(kPlain)), dir / "plain", 1);
    CHECK(u.ok && platform::read_text(dir / "plain/evil_name.txt") == "evil\n");
    // A method it leaves out: refused with its number, nothing written.
    u = unpack(put(dir, "delta.7z", bytes(kDelta)), dir / "delta", 1);
    CHECK(!u.ok && u.detail.find("method the app cannot unpack (3)") != std::string::npos);
    CHECK(empty_dir(dir / "delta"));
}

static void test_unsafe_paths() {
    using platform::EntryPath;
    std::string rel;
    CHECK(platform::archive_entry_path("Top/cores/a.dll", 1, &rel) == EntryPath::Ok && rel == "cores/a.dll");
    CHECK(platform::archive_entry_path("Top\\cores\\a.dll", 1, &rel) == EntryPath::Ok && rel == "cores/a.dll");
    CHECK(platform::archive_entry_path("Top/cores/a.dll", 0, &rel) == EntryPath::Ok && rel == "Top/cores/a.dll");
    CHECK(platform::archive_entry_path("Top", 1, &rel) == EntryPath::Skip && rel.empty());
    CHECK(platform::archive_entry_path("Top/a..b.txt", 1, &rel) == EntryPath::Ok && rel == "a..b.txt");
    CHECK(platform::archive_entry_path("Top/console.log", 1, &rel) == EntryPath::Ok);
    for (const char* bad : {"", "/etc/passwd", "\\Windows\\x.dll", "C:/x.dll", "C:x.dll", "Top/../x.dll", "../x.dll", "Top/..",
                            "Top\\..\\x.dll", "Top/./x.dll", "Top//x.dll", "Top/x.dll:stream", "Top/NUL", "Top/con.txt",
                            "Top/COM1.dll", "Top/lpt9", "Top/a?b", "Top/a*b", "Top/a|b", "Top/a\"b", "Top/a<b", "Top/a>b",
                            "Top/a\tb", "//server/share/x"})
        CHECK_MSG(platform::archive_entry_path(bad, 1, &rel) == EntryPath::Unsafe, bad);
    // In an archive: the whole unpacking is refused before anything is written.
    const fs::path dir = fresh_dir("unpack-unsafe");
    auto u = unpack(put(dir, "ok.7z", plain_named("Top/evil_name.txt")), dir / "ok", 1);
    CHECK_MSG(u.ok, u.detail); // the patched header is still a valid archive
    for (const char* name : {"Top/../e_name.txt", "/op/evil_name.txt", "C:/p/evil_name.tx", "Top\\..\\e_name.txt", "Top/evil:name.txt",
                             "Top/nul.vil_n.txt"}) {
        const fs::path out = dir / "out";
        u = unpack(put(dir, "bad.7z", plain_named(name)), out, 1);
        CHECK_MSG(!u.ok && u.detail.find("not safe to unpack") != std::string::npos, std::string(name) + ": " + u.detail);
        CHECK_MSG(empty_dir(out), name);
        CHECK(!fs::exists(dir / "e_name.txt") && !fs::exists(dir / "evil_name.txt"));
    }
}

static void test_damaged() {
    const fs::path dir = fresh_dir("unpack-damaged");
    // Not an archive at all, or no file.
    write_file(dir / "text.7z", "not an archive");
    auto u = unpack(dir / "text.7z", dir / "out", 1);
    CHECK(!u.ok && !u.cancelled && u.detail.find("not a 7z archive") != std::string::npos);
    u = unpack(dir / "absent.7z", dir / "out", 1);
    CHECK(!u.ok && u.detail.find("cannot open") != std::string::npos);
    // A changed byte in stored data: its CRC-32 tells.
    std::vector<uint8_t> b = bytes(kPlain);
    b[32] ^= 0x20;
    u = unpack(put(dir, "crc.7z", b), dir / "out", 1);
    CHECK(!u.ok && u.detail.find("CRC-32") != std::string::npos);
    // A changed byte in the header: refused before anything is written.
    b = bytes(kPlain);
    b[kPlainName + 40] ^= 0x01;
    u = unpack(put(dir, "header.7z", b), dir / "out", 1);
    CHECK(!u.ok && !u.detail.empty() && empty_dir(dir / "out"));
    // Changed bytes in packed data, at every place of each archive: never accepted with wrong
    // content (a change that leaves every file intact may pass, with the files right).
    struct Case {
        const char* hex;
        const char* file;
        const char* sha;
    };
    for (const Case& c : {Case{kTree, "readme.txt", "26972ec7a95df0320cf39c4d93ff3784a1282301e6121903cc2b05fef7f89ba1"},
                          Case{kBcj2, "prog.dll", "a641bdd84f3a19231a78bc275a2212fc8c7596d31855908f37e9dedf6e4eb98c"},
                          Case{kBcj, "prog.exe", "d0dc4ca1720dd7523e72179d6c577dea1e65d66f8924e2f934fe7ec781f98609"}}) {
        const std::vector<uint8_t> good = bytes(c.hex);
        int refused = 0, tries = 0;
        for (size_t at = 32; at < good.size(); at += 7) {
            std::vector<uint8_t> bad = good;
            bad[at] ^= 0x5A;
            u = unpack(put(dir, "flip.7z", bad), dir / "out", 1);
            tries++;
            if (!u.ok) {
                refused++;
                CHECK(!u.detail.empty() && !u.cancelled && !u.timed_out);
            } else {
                CHECK_MSG(platform::sha256_file(dir / "out" / c.file) == c.sha, std::to_string(at));
            }
        }
        CHECK_MSG(refused > tries / 2, c.file);
        // Cut short anywhere: refused.
        for (size_t len : {good.size() / 3, good.size() / 2, good.size() - 1}) {
            u = unpack(put(dir, "cut.7z", std::vector<uint8_t>(good.begin(), good.begin() + (std::ptrdiff_t)len)), dir / "out", 1);
            CHECK_MSG(!u.ok && !u.detail.empty(), std::to_string(len));
        }
    }
}

static void test_cancel_and_time() {
    const fs::path dir = fresh_dir("unpack-cancel");
    const fs::path a = put(dir, "tree.7z", bytes(kTree));
    fs::create_directories(dir / "out");
    std::atomic<bool> cancel{true};
    auto u = platform::unpack_archive(a, dir / "out", 1, {}, cancel);
    CHECK(!u.ok && u.cancelled && !u.timed_out && u.detail == "cancelled");
    CHECK(empty_dir(dir / "out"));
    // Cancelled from the progress callback while it runs (a tick after every 16-byte buffer): it
    // stops at the next buffer, the files part written.
    platform::set_unpack_buffer_size(16);
    platform::set_unpack_tick_interval(0);
    cancel = false;
    int ticks = 0;
    u = platform::unpack_archive(a, dir / "out", 1, {}, cancel, [&] {
        if (++ticks == 50) cancel = true;
    });
    CHECK(!u.ok && u.cancelled && !u.timed_out && u.detail == "cancelled" && ticks == 50);
    const bool all_done = platform::sha256_file(dir / "out/readme.txt") == "26972ec7a95df0320cf39c4d93ff3784a1282301e6121903cc2b05fef7f89ba1" &&
                          platform::sha256_file(dir / "out/cores/b.dll") == "19f2a4b976c8390457042c54cbaa196fe13b2747caddd9f160754a63029b8ac8" &&
                          platform::read_text(dir / "out/sub/deep/c.txt") == "deep file\n";
    CHECK(!all_done);
    // Without a cancel, the same run with a tick after every buffer ends whole.
    cancel = false;
    ticks = 0;
    std::error_code ec;
    fs::remove_all(dir / "whole", ec);
    fs::create_directories(dir / "whole");
    u = platform::unpack_archive(a, dir / "whole", 1, {}, cancel, [&] { ticks++; });
    CHECK(u.ok && ticks > 1000 && platform::read_text(dir / "whole/sub/deep/c.txt") == "deep file\n");
    platform::set_unpack_tick_interval(-1);
    platform::set_unpack_buffer_size(0);
    // No time left: it stops and fails.
    cancel = false;
    u = platform::unpack_archive(a, dir / "late", 1, {}, cancel, {}, 0);
    CHECK(!u.ok && u.timed_out && !u.cancelled && u.detail.find("did not finish") != std::string::npos);
}

} // namespace unpack_tests
