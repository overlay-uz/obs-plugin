/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "client_hello.hpp"

#include <random>
#include <string>
#include <vector>

#include "testing.hpp"

/*
 * Приветствие дороги: настоящие приветствия клиента нашего сервера и то, чем их портят.
 *
 * Заметки:
 * - `TLS13`, `TLS13_FILES`, `TLS12` и `RESUMED` записаны один раз программой на Go с `tls.Config` дорог сервера
 *   (`integrations/road`): обычное, путь к файлам, TLS 1.2 и возобновлённая сессия. Что сегодняшний клиент здоровается
 *   так же, держит тест Go `TestTheHelloOfEveryRoadNamesItsHostInTheOpen`.
 */

namespace {

using overlay::road::HelloVerdict;
using overlay::road::judge_hello;

const char *const API = "api.taps.uz";

const char *const TLS13 =
	"16030106330100062f03036010ae4add1692ae51c78ad5e85149363760f4808cb6d4236c89897f460ad2cc2068692e4ca5e0d9f67b22"
	"a691e1ae4cede64b7c4c8f3601e770791be16c836867001ac02bc02fc02cc030cca9cca8c009c013c00ac014130113021303010005cc"
	"00000010000e00000b6170692e746170732e757a000b00020100ff010001000017000000120000000500050100000000000a0010000e"
	"11ec11eb11ed00180019001d0017000d001c001a09040905090608040403080708050806040105010601050306030032001a00180804"
	"040308070805080604010501060105030603020102030010000e000c02683208687474702f312e31002b000504030403030033052b05"
	"2911ec04c0d980a4c1700361268af37a67ed28302a76a002b9394b11c6e052b5d1f6cdc7a344648199b5a08136440be5db7bb6f82f76"
	"999d3a71386a44c233f854c211098f9b88eb8a7c18f77d9df758e29796da812fb64c8a4acc2066cc6501310fcd023366d854f172702d"
	"01907a526b533391aa3a9e7f1c98c891138b1a2270a7bc49ac6fb3837ea12736a5066d27f5678271ce08b57c4ec32064464368b29c88"
	"266602750eadf95c01957c1d40b054eccb8fd622e121103e6265120c57e00c1cabc52111b61300e8a1b803194cab0f8979a2fc75738e"
	"913718138da97c623cd9083fe95b3070530f10765f97b79d34a967a7a10c270b4d91326af665af378bc14a9cca7677f8916efe652fc4"
	"e8bb64857354b17ab534857666372e879cea78473ae66a6d5645dca46ca8622acbf6aa30144b6f50556050673a26234062629974a616"
	"8896d5c077f125c069ba0fa4e6753bd96a7e5a776b571eda579437237c176898a1a2c034d74783b0cebf80b19108722daa68f25b5ebf"
	"10941e73b9e3a098c28483668cacfdacc1f6266ab7a90c3e75434a730a31b0af3f289914a63443e41d5c658d05d71c6a7b969eb14f4e"
	"1013a5982e5ca881b32cce1ba70e1d525508bb1224d48172f403ce81cef773367a07c57dfaad2de192099522e66caf18d9bc7bf375e2"
	"f626d41b103f00b270b4aa4102696ff37610d4bff4795b52b1778032cd4ba3ce83808ad83b651055469e7580c7b78efd22223e1212bc"
	"81b494c2c08a22330d1115ef0814d73257340c50ffab762a984de038726ac5180bd10fb1ba5ba59b3e24249ce86a46a96a1df5b36c8b"
	"035f0a4a0fd7416dfb733f0e0b12975b0ba387ac0b87930ff0b527ac7ebe499c1423ae91395d53d9c391f7724b1cbd188c7a78379c81"
	"a36f8ed96331804041e24022d67e31ca4078f50343e74db8153e305135ad7389143039efe70f4ed37c238188afa532b5094e117b5c8e"
	"940550e437cdfbc55156065d679cee9434779c41ac33be398b7705982e1d9a11c66b451d350e33a94a2e88b407ec2b2fac5a24ab5743"
	"e474dc6c83a3d650d5e61fdb75097bd559e386020eeab280b54e136b88720c8aba13b1f8f05df8629f4602374dc973fd0c2e98d2397d"
	"d1bd86040500c13cba471481270fb9c8af60a942e60a94153a7e4eb26e9a97151d7890bd60c10df30ec8242d6098a985e026b3050405"
	"950b0b72b16ae02f8a451700c5117d44215e233f3ffa6c1b434d2684332069cb6cda615301bf582ca0d0f886ed575f5490705bb43a2b"
	"583827545c8efb3644500e0d5aaf8486c34bdc2dc12c76d5e396dd693df2b31043816b653946df2cb948d213572b5105fa639dfcc551"
	"ba6bb9a265c0d54cf09907c9e0c812363ba0127f20b15da6c59c46d64835f8b587a9a20ad76db03941e5d9758d9068b5698744891b0d"
	"809ad4f30a32e68149ec2d5ed9499e45637c8735f3652eb88680897c53cbbb8d6b418ac653ba2cc0c8c6ab423a56708177832721c886"
	"541dbbbbba8716b0fe2745420b1e75bb78082098632476205bb936568088397827729b6c48b97f59ad76d095eb494139543d648618ed"
	"933171f33a6be1b82d74897118148f408045a4c2fb523641a58449d58d28baa3faea4a0f2f863b9353a468c434605934fa658241bebc"
	"e6b82adc006d3814778637a871c60a29b0a82f02de5a482e45735c2ec4b9ddf7510018006104183e350ca2a566594cff21f4ff472263"
	"088f07151e0ca589f24b2c2d66a44258672dbe2c016fb2cce6125d9e07a10d2d7dec049c504e0e5bfff0e4e9f87a2558a37b10a07ad1"
	"227e4300eea49e40960947d012f45ebf5a5c2280e9fbde355793";

const char *const TLS13_FILES =
	"16030106330100062f03038694cddbdd9daad680157894950f72e5bbd7d2257cc4f4e4791968f4a2e2fd562071c34c36f268b82ddc01"
	"3e87e8b3d1de5d7473d91a28f8b79e34ec538c5fa5da001ac02bc02fc02cc030cca9cca8c009c013c00ac014130113021303010005cc"
	"00000010000e00000b63646e2e746170732e757a000b00020100ff010001000017000000120000000500050100000000000a0010000e"
	"11ec11eb11ed00180019001d0017000d001c001a09040905090608040403080708050806040105010601050306030032001a00180804"
	"040308070805080604010501060105030603020102030010000e000c02683208687474702f312e31002b000504030403030033052b05"
	"2911ec04c0af86b29986c595070862bab50b082f8181ab47218db41953c00b26e1a879f4169fceb06fdde0ccf29821ef29894e0b8ec5"
	"84addaf5b55903c96b784a6d5448177b76c02b8c862193448a3c461a331f64728a74881eeb40dafb0476d1177f3c7c65d08f601c09b8"
	"77b368dc9afbf76a4cf93cf1d7763f455b2b777ed41a696aa19fef079b1a3631631753b26c61bd39a79a7291bc4b99f843ae1a981d3d"
	"a97457f231a4a905494c9f520ba37e7174ce3c6f1a81a981ea8da4a7ba7771828ffb8e9590c97186155a411faf6b330f6c136a619686"
	"764dbcc53fc1a04157caa8b0db1cd6c25911bc4fe07c7c6e33b39bc27813aacf6e34b06dc8564af704f9962b6b6b4dcd9874bd5536db"
	"f9a2d911673ac46759781e80c5a50bf0c3b04a8fa38ab1e0c67f7ae57940e97b06d091d5db55f589894699b649dc4dacd5cbd027ca31"
	"f0b483910973f17bcec213a9314cd78406172a8a0021b36f4575c406cdd1301c7e230f4f866d9f91a92e233d7cabc5103657828634b9"
	"aac37f40760bc2b0924a06b94a34f149728f466bca9ca3c4d66617cb4d61896d9018c298972f32fb6099c573b1ea50298856059abfae"
	"b14f4fa0056bcc3e7924a10d873e3e9b1f6a9888521cb7e5e80e0a158f2b56588f534b418a94fe993821476e4d71cd2938af907b8397"
	"d2be96e25035165a0b3733c1725f3053878868c94433a1aed7bb062275b8d8135e433bfde00e0d10851f04a163234e9eb6a92e7b8373"
	"6a6a2593a8be146027fc4e62d729be081d20f95129921559cbc9974c1e4560c520d2ada19c0e2f3a2ffe5896a4d85d03786716776f27"
	"598b44d13022f52e264481c27b03509b376a61832294a4eef26ef7f79f9639a88543120b5cc7243c664be608bae38c28662109db85da"
	"58a6bb8ba969f85ce2721935292c97ecb3234cb52c942067bb5361516cf5d71680635b8feb58f9e332c927237782c8250a607c925e76"
	"dbc54846c6f2c8c787b0490f2050c502704dd64f223a7edeb16f1420138e4bbaa8317c0a1a229035bfffe34e8495a8b292618c620d3a"
	"cc262cfa24d937c5b124ae706966598261206aa973a0a9d4475f681aa9789576e7fb2ca95b8010107995d6741ef239b1c08a561224c7"
	"2ac978107f35814d9d5821c28291bb6c19ea0b998a924abb689717744987eb78845059b4bb9d55ec3e73022d2f524593556eeab5bb00"
	"402c8dc97dfc24bcc8150f1cd2bf5b7921e56b000d37acf29c45fa807843934ed9b31c118a806c177a066024cdc91217393303e038ac"
	"cb72ba855859c40d1603b6f32498a9317b134c2d75fb314a14c55cba1d608a4908d96e21a31705186861d6c95ee2a7277c60259b10cc"
	"7096b43c56c146185fe86e1aec89fb06a21f773d2f107638297c54897a37e66b36256b2ff20b0e7c5b0253ccd409ca166cc62c496836"
	"e28740f3bd5599b436cb35611b856309caac94626c35c81d323d6a53bbdbd0abe1a7bf0d8a1362104c5a231799135a3eb400f2786018"
	"c7ae08c53cccf30e9eb365f3c7134367721976552e6cb06a8405f3c0768058549d9716062c4f71b7200be91f18103cd03c43a7c21613"
	"3209c1e9cd4a052bdccbb596ccba00f3375129930c884f5806a1f2903fac8ac425f53d246323a21ac80ca92a462f5b3f8dd3f7277995"
	"8052a7fb3b7d963205612cfd55aa803f9f608b0a18d3b46964785f532e7682fb2b0018006104bb9ffaeb11f04ce15bcab9ec77168f34"
	"658d1b3dd984903ce52102f58df96f59aac31ac1202eac76e5a4b17d905d16393860ca84accde4b8785824ffaee17a9a1d46b7ad4786"
	"9b26fbb570319a4226142187d1af44e7cd7f7aa8e6704b01563c";

const char *const TLS12 =
	"16030100f0010000ec0303574b2af5886f6b85fb37bff1a45f7a63f35b663e4ed673b1aa20ba949407072820dc9a345a4da7498bc095"
	"c56a9897c187821a7e9bce2ca0995ab6e5f1e1d80d770014c02bc02fc02cc030cca9cca8c009c013c00ac0140100008f00000010000e"
	"00000b6170692e746170732e757a000b00020100ff010001000017000000120000000500050100000000000a000a000800180019001d"
	"0017000d0016001408040403080708050806040105010601050306030032001a00180804040308070805080604010501060105030603"
	"020102030010000e000c02683208687474702f312e31002b0003020303";

const char *const RESUMED =
	"16030106d5010006d10303d4e0879cbcbd80a89bb74b6271292fbe29ee492a324ff349ba0ebd78c6caf8602054b1a606043e25b8413a"
	"c9f27e9b618bc3fc576c7034c571eb2fa6cb35bb66a8001ac02bc02fc02cc030cca9cca8c009c013c00ac0141301130213030100066e"
	"00000010000e00000b6170692e746170732e757a000b0002010000230000ff010001000017000000120000000500050100000000000a"
	"0010000e11ec11eb11ed00180019001d0017000d001c001a09040905090608040403080708050806040105010601050306030032001a"
	"00180804040308070805080604010501060105030603020102030010000e000c02683208687474702f312e31002b0005040304030300"
	"33052b052911ec04c056bc07228b2b0902a3c83bcfc0e55444627d5ac75d74554b33a638a3a2bbe720582e7461d75c328a458e3051cb"
	"55154815e214cf3a41522549e09642fea41206f28e252cbed7e75d07aa56ff814c08aa9bb00ba343380c040884c92bb3f5789837b723"
	"9b6061ebb4a410e0463ffa13284644555a6f56111d3e86626e05657581754030ce4eb52079c39f41d74494469c6b81cf44fc7e6f49aa"
	"6bfa4a9c41249f380cadf08669c40d485918c077305927ce3a4c95bf21456d0741a8fb80f6272e1b70a9b692b574b0694af404e00571"
	"60636d98a97ac5327d3d759684d58a304379e2e15a5b29150b453476b9110b1a2a85153cbd4bb75eb17225e60588787997d226649acb"
	"46ea63916ca4e9a0142037ce9f5c66e7625150cbaa37d6c5b2cbaa97163013c6221406c34de491de9258d9024e00d859aab539c3d3b1"
	"52d51316228c39a36d04a692d68a2b86a1125bac8ade4856fd656674a8ccfc8baf9ebc233c63ba06f94e4f5b59039b27947344483540"
	"4d79c0d6475d93641ec8c2cba6307c10213e841275a9c2518ad093f080b8de0a9212963b3a4415365a87dd3978fec9359d071c741aa8"
	"6580685e574a683a50302b2833499953129ecbd8aab831a7b7721ed0b49152881127962df2a3c35907af551b0193fc66ea027b7fc98a"
	"736a37b4f2b2da14a93a793cf204737e11cd1393897ae17036ea8964d8c282b22c00fc6320aa9c641c06a9fac0f580c052ca157af085"
	"ca234ddd90681e77a147074f4a60cad45952a025c129710d566c2e1ae4405665c3b548641ad102625ccf68e005a1a1ba087144147212"
	"12f0713703976f3269e17862082586874cce9047016984acc624ab5f7771d9db53329bbb7271872b7a48d968755ae9315fe50e492b1c"
	"3f618c862a2ab8116e18819abb42103d5589ee7caedf98ccf07460db00518d8c8f71ac7936984b46c4405b5c37e905789c13c15af0a5"
	"b2e1194b10181d5888d47868e06acc0dc4336a75b969a89281120136001a1dacc0e173bb00a79157b71b36f83f5bfb55d4f86d3efca7"
	"c9375ce090a609ac1086a57f1955692abaa5b082acb3f3425fbc587a41cd92cc7ef4801933dacb92e4c52e6b31df813938f1a593f62d"
	"a2503359852f17f01734389e3ecb6cb3b604d11c67d3cc978e604a88368c9a338c5e4c957589c0ca0067d1559fa6dbc4e247bd773886"
	"e7815b638492254a0972c58b6530b945315636214f4a3c4271e02d2f402b48d78e24e64d26532722e8757508597be088f843584816c2"
	"9b514fb2e993b1d8136cc680b076107ed03c58937ca69490bacb68e0f62f4c675fc4b89e848a6ce8a24bafa0abc1b0bc34e175a6f903"
	"9f156a58947c3cb646f7d252e436036903274ac722e5955a1aa14bc0197fff71cf70da31f1d62d840a5f7c301094e96d8e2a9bd07510"
	"34d834b8921809413c8a787c035a258b3a4ebf3a597f1714517481b1cca154b75880b711fbe6371ee825227b7f2300925cd0116c1b3d"
	"8eda4ccf65b53423167a930114e53c0cdc12397a1a22e1b89aa520a03b300e258e37a6778d211e5273437e03c8cde9194c77ce9a3b97"
	"02b2a893c481b24ab1d9c10a4e3c0de02304c981ceecb5899450411b13d66cd7680ff15b74044eb52664058870bacacb208cc0115ddb"
	"92f16e39f421edcbc672e00255402ad1b49310b302c173ac2c177e067165aecb9f42241e4d0018006104ee027f3d65ac0e47732ff5e5"
	"c35d51cc6e84b936242382e2ddf99f8bc4297edfe8365b18c6cdf767ffee9db6620268da6d222a0ca06f530328801bbde5bb859df5fd"
	"ec710282474086b0778d69a9b23fe52931aa5a326ca840a60b7ec5160a83002d0002010100290094006f00699a557f1637a4a47ce985"
	"d7f4ad91d713eda9f4192914438dcba46d75dc68e609b2cf822f3bdd37905520844428358f7652001dcb1da3aac0d9159d5780c716e1"
	"ca45c2a2fc69b560f9ed2c23f18fb10a564c2e12d48e01295df11865d2de92ff90ac113e90d78cdcd757af934c002120fc16a9d870d8"
	"ceb865ff774d02fcd644c8bb62fa4004f173b32ca305c7baeced";

std::string from_hex(const char *hex)
{
	std::string bytes;

	for (const char *at = hex; *at != 0; at += 2) {
		bytes += static_cast<char>(std::stoi(std::string(at, 2), nullptr, 16));
	}

	return bytes;
}

/* sized — `body` с длиной в `width` байтах перед ним; `lie` — на сколько длина врёт. */
std::string sized(size_t width, const std::string &body, int lie = 0)
{
	size_t size = body.size() + static_cast<size_t>(lie);
	std::string bytes;

	for (size_t i = width; i > 0; i--) {
		bytes += static_cast<char>(size >> (8 * (i - 1)) & 0xff);
	}

	return bytes + body;
}

std::string extension(int kind, const std::string &body, int lie = 0)
{
	return std::string({static_cast<char>(kind >> 8), static_cast<char>(kind & 0xff)}) + sized(2, body, lie);
}

std::string entry(const std::string &name, char kind = 0, int lie = 0)
{
	return std::string(1, kind) + sized(2, name, lie);
}

std::string server_name(const std::string &name)
{
	return extension(0, sized(2, entry(name)));
}

/* Lies — на сколько врёт каждая длина приветствия. */
struct Lies {
	int record = 0;
	int message = 0;
	int session = 0;
	int ciphers = 0;
	int compression = 0;
	int extensions = 0;
};

/* message_of — `ClientHello` с расширениями `extensions`; `after` — лишние байты в его конце. */
std::string message_of(const std::string &extensions, const Lies &lies = {}, const std::string &after = "")
{
	std::string body =
		std::string("\x03\x03", 2) + std::string(32, 'r') + sized(1, std::string(32, 's'), lies.session) +
		sized(2, std::string("\x13\x01\x13\x02", 4), lies.ciphers) +
		sized(1, std::string(1, 0), lies.compression) + sized(2, extensions, lies.extensions) + after;

	return std::string(1, 1) + sized(3, body, lies.message);
}

std::string record_of(const std::string &message, int lie = 0, char kind = 22, char major = 3)
{
	return std::string({kind, major, 1}) + sized(2, message, lie);
}

std::string hello_of(const std::string &extensions, const Lies &lies = {})
{
	return record_of(message_of(extensions, lies), lies.record);
}

const std::string OTHERS = extension(10, sized(2, "\x11\xec")) + extension(23, "");

bool right(const std::string &bytes)
{
	return judge_hello(bytes, API) == HelloVerdict::Right;
}

bool wrong(const std::string &bytes)
{
	return judge_hello(bytes, API) == HelloVerdict::Wrong;
}

} // namespace

OVERLAY_TEST(TheHellosOfOurServerOpenTheirOwnPlaceAndNoOther)
{
	CHECK(right(from_hex(TLS13)));
	CHECK(right(from_hex(TLS12)));
	CHECK(right(from_hex(RESUMED)));
	CHECK(wrong(from_hex(TLS13_FILES)));
	CHECK(judge_hello(from_hex(TLS13_FILES), "cdn.taps.uz") == HelloVerdict::Right);
	CHECK(judge_hello(from_hex(TLS13), "idonate.uz") == HelloVerdict::Wrong);
}

OVERLAY_TEST(AHelloCutAtAnyByteIsOnlyNotFinishedYet)
{
	for (const char *hex : {TLS13, TLS12, RESUMED}) {
		const std::string whole = from_hex(hex);
		size_t early = 0;

		for (size_t size = 0; size < whole.size(); size++) {
			early += judge_hello(whole.substr(0, size), API) == HelloVerdict::More ? 0 : 1;
		}

		CHECK(early == 0);
	}
}

OVERLAY_TEST(AHelloInRecordsOfAnySizeIsReadWhole)
{
	const std::string message = from_hex(TLS13).substr(5);

	for (size_t size : {1U, 3U, 4U, 5U, 100U, 1500U}) {
		std::string bytes;

		for (size_t at = 0; at < message.size(); at += size) {
			bytes += record_of(message.substr(at, size));
		}

		CHECK(right(bytes));
		CHECK(judge_hello(bytes.substr(0, bytes.size() - 1), API) == HelloVerdict::More);
	}
}

OVERLAY_TEST(OnlyTheOpenNameOfThePlaceIsTheRightOne)
{
	CHECK(right(hello_of(OTHERS + server_name(API))));
	CHECK(right(hello_of(server_name("API.Taps.UZ") + OTHERS)));

	CHECK(wrong(hello_of(server_name("example.com"))));
	CHECK(wrong(hello_of(server_name("api.taps.uz."))));
	CHECK(wrong(hello_of(server_name("api.taps.u"))));
	CHECK(wrong(hello_of(server_name("xapi.taps.uz"))));
	CHECK(wrong(hello_of(server_name(std::string("api.taps.uz\0.example.com", 24)))));
	CHECK(wrong(hello_of(server_name(""))));
	CHECK(wrong(hello_of(OTHERS)));
	CHECK(wrong(hello_of("")));
}

OVERLAY_TEST(TwoNamesOrANameOfAnotherKindAreWrong)
{
	CHECK(wrong(hello_of(server_name(API) + server_name(API))));
	CHECK(wrong(hello_of(server_name("example.com") + server_name(API))));
	CHECK(wrong(hello_of(extension(0, sized(2, entry(API) + entry("example.com"))))));
	CHECK(wrong(hello_of(extension(0, sized(2, entry(API, 1))))));
	CHECK(wrong(hello_of(extension(0, ""))));
}

OVERLAY_TEST(AnEncryptedHelloIsWrongThoughItsOuterNameIsOurs)
{
	CHECK(wrong(hello_of(server_name(API) + extension(0xfe0d, "sealed"))));
	CHECK(wrong(hello_of(extension(0xfe0d, "") + server_name(API))));
}

OVERLAY_TEST(WhatIsNotATlsHelloIsWrong)
{
	const std::string message = message_of(server_name(API));
	std::string answer = message;

	answer[0] = 2;

	CHECK(wrong("GET / HTTP/1.1\r\nHost: api.taps.uz\r\n\r\n"));
	CHECK(wrong(record_of(message, 0, 23)));
	CHECK(wrong(record_of(message, 0, 22, 2)));
	CHECK(wrong(record_of(answer)));
	CHECK(wrong(record_of("") + record_of(message)));
}

OVERLAY_TEST(BytesBesideTheHelloInItsRecordAreWrongAndTheNextRecordsAreNotRead)
{
	const std::string message = message_of(server_name(API));

	CHECK(wrong(record_of(message + message_of(server_name("example.com")))));
	CHECK(wrong(record_of(message_of(server_name(API), {}, "x"))));
	CHECK(wrong(hello_of(server_name(API) + extension(10, "", 5))));
	CHECK(right(record_of(message) + "whatever follows"));
}

OVERLAY_TEST(AHelloLongerThanItsLimitIsWrong)
{
	const std::string message = message_of(server_name(API) + extension(21, std::string(17000, 0)));
	const std::string big = record_of(message.substr(0, 9000)) + record_of(message.substr(9000));

	CHECK(judge_hello(big.substr(0, overlay::road::HELLO_BYTES - 1), API) == HelloVerdict::More);
	CHECK(wrong(big.substr(0, overlay::road::HELLO_BYTES)));
	CHECK(wrong(big));
	CHECK(wrong(record_of(message)));
}

OVERLAY_TEST(ALieInAnyLengthIsNeverTheRightHello)
{
	const std::string good = OTHERS + server_name(API);

	for (int lie : {-1, 1, 2, 100, 250}) {
		Lies lies[6];

		lies[0].record = lie;
		lies[1].message = lie;
		lies[2].session = lie;
		lies[3].ciphers = lie;
		lies[4].compression = lie;
		lies[5].extensions = lie;

		for (const Lies &one : lies) {
			CHECK(!right(hello_of(good, one)));
			CHECK(!right(hello_of(good, one) + std::string(300, 0)));
		}

		CHECK(!right(hello_of(extension(0, sized(2, entry(API)), lie) + OTHERS)));
		CHECK(!right(hello_of(extension(0, sized(2, entry(API), lie)) + OTHERS)));
		CHECK(!right(hello_of(extension(0, sized(2, entry(API, 0, lie))) + OTHERS)));
		CHECK(!right(hello_of(extension(10, sized(2, "\x11\xec"), lie) + server_name(API))));
	}
}

OVERLAY_TEST(AHundredThousandSpoiledHellosReadNothingPastTheirEnd)
{
	const std::vector<std::string> hellos = {from_hex(TLS12), hello_of(OTHERS + server_name(API)), from_hex(TLS13)};
	std::mt19937 dice(20261231);
	int strangers = 0;

	for (int round = 0; round < 100000; round++) {
		std::string bytes = hellos[dice() % hellos.size()];

		for (unsigned int spoiled = dice() % 4 + 1; spoiled > 0; spoiled--) {
			// половина порч — в начале, где стоят длины
			size_t among = dice() % 2 == 0 ? bytes.size() : bytes.size() / 4;

			bytes[dice() % among] = static_cast<char>(dice());
		}

		bytes.resize(dice() % 3 == 0 ? dice() % (bytes.size() + 1) : bytes.size());

		std::string lower = bytes;

		for (char &letter : lower) {
			letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
		}

		strangers += right(bytes) && lower.find(API) == std::string::npos ? 1 : 0;
	}

	CHECK(strangers == 0);
}
