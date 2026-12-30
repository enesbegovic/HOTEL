#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <mutex>
#include <map>
#include <chrono>
#include <sodium.h>
#include "Baza.h"
using json = nlohmann::json;
struct Sesije {
	string UserName;
	string Uloga;
	std::chrono::steady_clock::time_point Vrijeme;
};
struct Pokusaji {
	int brojPokusaja = 0;
	std::chrono::steady_clock::time_point BlokadaDo{};
};
string PozivalacIzTokena(const httplib::Request& req, map<string, Sesije>& sesije, mutex& sesijeMutex) {
	string auth = req.get_header_value("Authorization");
	string Prefiks = "Bearer ";
	if (auth.rfind(Prefiks, 0) != 0) {
		return "";
	}
	string token = auth.substr(Prefiks.size());
	auto it = sesije.find(token);
	if (it == sesije.end()) {
		return "";
	}
	return it->second.UserName;
}
int main() {
	if (sodium_init() < 0) {
		std::cout << "Libsodium nije inicijaliziran" << std::endl;
		return 1;
	}
	Baza baza("Hotel.db");
	std::map<string, Sesije>sesije;
	std::map<string, Pokusaji>pokusaji;
	std::mutex sesijeMutex;
	std::mutex ulogaMutex;
	baza.KreirajTabelu();
	baza.KreirajIndex();
	httplib::SSLServer server("cert.pem","key.pem");
	if (!server.is_valid()) {
		std::cout << "Greska:Certifikat ili kljuc nije ucitan" << std::endl;
		return 1;
	}
	server.set_pre_routing_handler([&sesije, &sesijeMutex](const httplib::Request& req, httplib::Response& res) {
		if (req.path == "/" || req.path == "/register" || req.path == "/login") {
			return httplib::Server::HandlerResponse::Unhandled;
		}
		string auth = req.get_header_value("Authorization");
		string Prefiks = "Bearer ";
		if (auth.rfind(Prefiks, 0) == 0) {
			string token = auth.substr(Prefiks.size());
			std::lock_guard<mutex>lock(sesijeMutex);
			auto it = sesije.find(token);
			if (it != sesije.end() && it->second.Vrijeme > std::chrono::steady_clock::now()) {
				bool DozvoljenoZaCitanje = (req.method == "GET" && (req.path.rfind("/sobe", 0) == 0 || req.path == "/moje-rezervacije" || req.path == "/moji-racuni"))
					|| req.path == "/logout";
				if (DozvoljenoZaCitanje) {
					return httplib::Server::HandlerResponse::Unhandled;
				}
				if (it->second.Uloga == "admin") {
					return httplib::Server::HandlerResponse::Unhandled;
				}
				res.status = 403;
				res.set_content("{\"Greska\":\"Nemate dozvolu za ovu akciju\"}", "application/json");
				return httplib::Server::HandlerResponse::Handled;
			}
		}
		res.status = 401;
		res.set_content("{\"Greska\":\"Nevazeci ili istekao token\"}", "application/json");
		return httplib::Server::HandlerResponse::Handled;
		});
	server.Put("/korisnici/:username/uloga", [&baza, &sesije, &sesijeMutex, &ulogaMutex](const httplib::Request& req, httplib::Response& res){
		json tijelo = json::parse(req.body, nullptr, false);
		if (tijelo.is_discarded() || !tijelo.is_object() || !tijelo.contains("uloga") || !tijelo["uloga"].is_string()) {
			res.status = 400;
			res.set_content("{\"Greska\":\"Nevalidno tijelo\"}", "application/json");
			return;
		}
		string NovaUloga = tijelo["uloga"];
		if (NovaUloga != "admin" && NovaUloga != "korisnik") {
			res.status = 400;
			res.set_content("{\"Greska\":\"Nedozvoljena uloga\"}", "application/json");
			return;
		}
		string auth = req.get_header_value("Authorization");
		string Prefiks = "Bearer ";
		string token = auth.substr(Prefiks.size());
		string Pozivalac;
		{
			std::lock_guard<mutex>lockSesije(sesijeMutex);
			auto it = sesije.find(token);
			if (it == sesije.end()) {
				res.status = 401;
				res.set_content("{\"Greska\":\"Neispravan token\"}", "application/json");
				return;
			}
			Pozivalac = it->second.UserName;
		}
		string Meta=req.path_params.at("username");
		std::lock_guard<mutex>lockUloga(ulogaMutex);
		string StaraUloga = baza.UzmiUlogu(Meta);
		if (StaraUloga.empty()) {
			res.status = 404;
			res.set_content("{\"Greska\":\"Korisnik ne postoji\"}", "application/json");
			return;
		}
		if (StaraUloga == NovaUloga) {
			res.status = 200;
			res.set_content("{\"Poruka\":\"Uloga je vec promijenjena\"}", "application/json");
			return;
		}
		if (StaraUloga == "admin") {
			int BrojAdmina = baza.BrojAdmina("admin");
			if (BrojAdmina < 0) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska baze\"}", "application/json");
				return;
			}
			if (BrojAdmina <= 1 || Meta == Pozivalac) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Ne mozete ukloniti posljednjeg admina ili sami sebe\"}", "application/json");
				return;
			}
		}
		if (!baza.PostaviUlogu(Meta, "uloga")) {
			res.status = 400;
			res.set_content("{\"Greska\":\"Greska pri azuriranju uloge\"}", "application/json");
			return;
		}
		{
			std::lock_guard<mutex>lockSesije(sesijeMutex);
			for (auto it = sesije.begin(); it != sesije.end();) {
				if (it->second.UserName == Meta) {
					it = sesije.erase(it);
				}
				else {
					++it;
				}
			}
		}
		res.status = 200;
		res.set_content("{\"Poruka\":\"Uloga uspijesno postavljena\"}", "application/json");
		});
	server.Put("/korisnici/:username/gost", [&baza, &ulogaMutex](const httplib::Request& req, httplib::Response& res) {
		json tijelo = json::parse(req.body, nullptr, false);
		if (tijelo.is_discarded() || !tijelo.is_object() || !tijelo.contains("jmbg") || !tijelo["jmbg"].is_string()) {
			res.status = 400;
			res.set_content("{\"Greska\":\"Neispravno tijelo\"}", "application/json");
			return;
		}
		string JMBG = tijelo["jmbg"];
		string Meta = req.path_params.at("username");
		std::lock_guard<mutex>lock(ulogaMutex);
		int GostID = baza.GostPostoji(JMBG);
		if (GostID == -1) {
			res.status = 404;
			res.set_content("{\"Greska\":\"Gost ne postoji\"}", "application/json");
			return;
		}
		if (baza.UzmiUlogu(Meta).empty()) {
			res.status = 404;
			res.set_content("{\"Greska\":\"Korisnik ne postoji\"}", "application/json");
			return;
		}
		if (baza.GostImaRacun(GostID)) {
			res.status = 409;
			res.set_content("{\"Greska\":\"Gost vec ima racun\"}", "application/json");
			return;
		}
		if (!baza.PoveziGostaSaRacunom(JMBG, Meta)) {
			res.status = 500;
			res.set_content("{\"Greska\":\"Povezivanje gosta sa racunom nije uspijelo\"}", "application/json");
			return;
		}
		res.status = 200;
		res.set_content("{\"Poruka\":\"Uspijesno povezani gost i racun\"}", "application/json");
		});
	server.Get("/", [](const httplib::Request& req, httplib::Response& res) {
		res.set_content("Server radi!!!", "text/plain");
		});
	server.Post("/register", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			string UserName = tijelo.at("username");
			string PassWord = tijelo.at("password");
			char hash[crypto_pwhash_STRBYTES];
			if (crypto_pwhash_str(hash, PassWord.c_str(), PassWord.size(), crypto_pwhash_OPSLIMIT_INTERACTIVE, crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Hashiranje nije uspijelo\"}", "application/json");
				return;
			}
			baza.DodajKorisnika(UserName, hash);
			json Poruka;
			Poruka["Poruka"] = "Korisnik uspijesno dodan";
			res.status = 201;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Post("/login", [&baza, &sesije, &sesijeMutex, &pokusaji](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			string UserName = tijelo.at("username");
			string PassWord = tijelo.at("password");
			auto sada = std::chrono::steady_clock::now();
			{
				std::lock_guard<mutex>lock(sesijeMutex);
				auto it = pokusaji.find(UserName);
				if (it != pokusaji.end() && it->second.brojPokusaja >= 5) {
					if (it->second.BlokadaDo > sada) {
						auto ostatak = std::chrono::duration_cast<std::chrono::seconds>(it->second.BlokadaDo - sada).count();
						res.status = 429;
						res.set_header("Retry-After", to_string(ostatak));
						res.set_content("{\"Greska\":\"Previse neuspijelih pokusaja, pokusajte kasnije\"}", "application/json");
						return;
					}
					pokusaji.erase(it);
				}
			}
			string hash = baza.UzmiHash(UserName);
			if (hash.empty() || crypto_pwhash_str_verify(hash.c_str(), PassWord.c_str(), PassWord.size()) != 0) {
				{
					std::lock_guard<mutex>lock(sesijeMutex);
					auto& p = pokusaji[UserName];
					p.brojPokusaja++;
					if (p.brojPokusaja >= 5) {
						p.BlokadaDo = sada + std::chrono::minutes(10);
					}
				}
				res.status = 401;
				res.set_content("{\"Greska\":\"Nepostojece korisnicko ime ili lozinka\"}", "application/json");
				return;
			}
			unsigned char bajtovi[32];
			randombytes_buf(bajtovi, sizeof bajtovi);
			char token[sodium_base64_ENCODED_LEN(sizeof bajtovi,sodium_base64_VARIANT_URLSAFE_NO_PADDING)];
			sodium_bin2base64(token, sizeof token, bajtovi, sizeof bajtovi, sodium_base64_VARIANT_URLSAFE_NO_PADDING);
			string Uloga = baza.UzmiUlogu(UserName);
			{
				std::lock_guard<mutex>lock(sesijeMutex);
				pokusaji.erase(UserName);
				for (auto it = sesije.begin(); it != sesije.end();) {
					if (it->second.Vrijeme < std::chrono::steady_clock::now()) {
						it = sesije.erase(it);
					}
					else {
						++it;
					}
				}
				sesije[token] = { UserName,Uloga,std::chrono::steady_clock::now() + std::chrono::hours(1) };
			}
			json Poruka;
			Poruka["Token"] = token;
			res.status = 200;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Post("/logout", [&sesije, &sesijeMutex](const httplib::Request& req, httplib::Response& res) {
		string auth = req.get_header_value("Authorization");
		string Prefiks = "Bearer ";
		string token = auth.substr(Prefiks.size());
		{
			std::lock_guard<mutex>lock(sesijeMutex);
			sesije.erase(token);
		}
		res.status = 200;
		res.set_content("{\"Poruka\":\"Odjava uspijesna\"}", "application/json");
		});
	server.Get("/sobe", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Soba>sobe = baza.UzmiSveSobe();
		json rezultat = json::array();
		for (const auto& s : sobe) {
			json js;
			js["ID"] = s.ID;
			js["Broj Sobe"] = s.BrojSobe;
			js["Smjestajni Kapacitet"] = s.Kapacitet;
			js["Cijena Po Danu"] = s.CijenaPoDanu;
			js["Status Sobe"] = s.Status;
			rezultat.push_back(js);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Post("/sobe", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			int BrojSobe = tijelo.at("brojsobe");
			int Kapacitet = tijelo.at("kapacitet");
			int Cijena = tijelo.at("cijena");
			int rezultat=baza.DodajSobu(BrojSobe, Kapacitet, Cijena);
			if (rezultat == 0) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Soba vec postoji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri dodavanju sobe\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Soba uspijesno dodana";
			res.status = 201;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"]=e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Put("/sobe/:brojsobe/status", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			int BrojSobe = std::stoi(req.path_params.at("brojsobe"));
			json tijelo = json::parse(req.body);
			string Status = tijelo.at("status");
			int rezultat=baza.AzurirajStatusSobe(BrojSobe, Status);
			if (rezultat == -2) {
				res.status = 400;
				res.set_content("{\"Greska\":\"Nevazeci status sobe\"}", "application/json");
				return;
			}
			if (rezultat == 0) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Trazea soba ne postoji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri azuriranju statusa sobe\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Status sobe uspijesno azuriran";
			res.status = 200;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch(const std::exception&e){
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Get("/sobe/slobodne", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Soba>sobe = baza.UzmiSveSlobodneSobe("slobodna");
		json rezultat = json::array();
		for (const auto& s : sobe) {
			json js;
			js["ID"] = s.ID;
			js["Broj Sobe"] = s.BrojSobe;
			js["Smjestajni Kapacitet"] = s.Kapacitet;
			js["Cijena Po Danu"] = s.CijenaPoDanu;
			js["Status Sobe"] = s.Status;
			rezultat.push_back(js);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/sobe/zauzete", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Soba>sobe = baza.UzmiSveZauzeteSobe("zauzeta");
		json rezultat = json::array();
		for (const auto& s : sobe) {
			json js;
			js["ID"] = s.ID;
			js["Broj Sobe"] = s.BrojSobe;
			js["Smjestajni Kapacitet"] = s.Kapacitet;
			js["Cijena Po Danu"] = s.CijenaPoDanu;
			js["Status Sobe"] = s.Status;
			rezultat.push_back(js);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/sobe/naodrzavanju", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Soba>sobe = baza.UzmiSveSobeNaOdrzavanju("na odrzavanju");
		json rezultat = json::array();
		for (const auto& s : sobe) {
			json js;
			js["ID"] = s.ID;
			js["Broj Sobe"] = s.BrojSobe;
			js["Smjestajni Kapacitet"] = s.Kapacitet;
			js["Cijena Po Danu"] = s.CijenaPoDanu;
			js["Status Sobe"] = s.Status;
			rezultat.push_back(js);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/gosti", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Gost>gosti = baza.UzmiSveGoste();
		json rezultat = json::array();
		for (const auto& g : gosti) {
			json jg;
			jg["ID"] = g.ID;
			jg["Ime i Prezime"] = g.ImePrezime;
			jg["E-mail Adresa"] = g.email;
			rezultat.push_back(jg);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/rezervacije", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Rezervacija>rezervacije = baza.UzmiSveRezervacije();
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/rezervacije/nacekanju", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Rezervacija>rezervacije = baza.UzmiSveRezervacijeNaCekanju("na cekanju");
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/rezervacije/utoku", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Rezervacija>rezervacije = baza.UzmiSveRezervacijeUToku("u toku");
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/rezervacije/zavrsene", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Rezervacija>rezervacije = baza.UzmiSveRezervacijeZavrsena("zavrsena");
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/rezervacije/otkazane", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Rezervacija>rezervacije = baza.UzmiSveRezervacijeOtkazana("otkazana");
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/moje-rezervacije", [&baza, &sesije, &sesijeMutex](const httplib::Request& req, httplib::Response& res) {
		auto username = PozivalacIzTokena(req, sesije, sesijeMutex);
		int GostID = baza.UzmiGostID(username);
		if (GostID == -1) {
			res.status = 403;
			res.set_content("{\"Greska\":\"Racun nije povezan sa gostom\"}", "application/json");
			return;
		}
		std::vector<Rezervacija>rezervacije = baza.UzmiMojeRezervacije(GostID);
		json rezultat = json::array();
		for (const auto& r : rezervacije) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Broj Sobe"] = r.BrojSobe;
			jr["Datum Pocetka Rezervacije"] = r.datumPocetka;
			jr["Datum Kraja Rezervacije"] = r.datumKraja;
			jr["Status Rezervacije"] = r.status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Post("/novigost/novarezervacija", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			string ImePrezime = tijelo.at("imeprezime");
			string JMBG = tijelo.at("jmbg");
			string Email = tijelo.at("email");
			int BrojSobe = tijelo.at("brojsobe");
			string Pocetak = tijelo.at("pocetak");
			string Kraj = tijelo.at("kraj");
			if (Pocetak > Kraj) {
				res.status = 400;
				res.set_content("{\"Greska\":\"Pocetak rezervacije mora biti prije kraja rezervacije\"}", "application/json");
				return;
			}
			int novaRezervacijaID=baza.DodajGostaIZakaziRezervaciju(ImePrezime, JMBG, Email, BrojSobe, Pocetak, Kraj);
			if (novaRezervacijaID == 0) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Rezervacija vec postoji za trazeni vremenski period\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -3) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Gost s tim jmbg-om vec postoji\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -2) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Trazena soba ne postoji\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri zakazivanju rezervacije\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Uspijeno dodani gost i rezervacija";
			Poruka["RezervacijaID"] = novaRezervacijaID;
			res.status = 201;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Put("/rezervacije/:rezervacijaID/:brojsobe/status", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			int RezervacijaID = std::stoi(req.path_params.at("rezervacijaID"));
			int BrojSobe = std::stoi(req.path_params.at("brojsobe"));
			json tijelo = json::parse(req.body);
			string Status = tijelo.at("status");
			int rezultat=baza.AzurirajStatusRezervacijeIStatusSobe(RezervacijaID, BrojSobe, Status);
			if (rezultat == -3) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Ne postoji trazena rezervacija\"}", "application/json");
				return;
			}
			if (rezultat == -2) {
				res.status = 400;
				res.set_content("{\"Greska\":\"Nevazeci status rezervacije\"}", "application/json");
				return;
			}
			if (rezultat == -4) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Trazena soba ne priprada ovoj rezervaciji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri azuriranju statusa rezervacije\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Uspijesno azurirani status rezrvacije i status sobe";
			res.status = 200;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Post("/postojecigost/novarezervacija", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			string JMBG = tijelo.at("jmbg");
			int BrojSobe = tijelo.at("brojsobe");
			string Pocetak = tijelo.at("pocetak");
			string Kraj = tijelo.at("kraj");
		    int novaRezervacijaID=baza.ZakaziRezervacijuPostojecemGostu(JMBG, BrojSobe, Pocetak, Kraj);
			if (novaRezervacijaID == -2) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Trazena soba ne postoji\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -3) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Rezervacija za trazeni vremenski period vec postoji\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -4) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Trazeni gost ne postoji\"}", "application/json");
				return;
			}
			if (novaRezervacijaID == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri zakazivanju rezervacije postojecem gostu\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Uspijesno zakazana rezervacije";
			Poruka["RezervacijaID"] = novaRezervacijaID;
			res.status = 201;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Get("/racuni", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Racun>racuni = baza.UzmiSveRacune();
		json rezultat = json::array();
		for (const auto& r : racuni) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Rezervacija ID"] = r.RezervacijaID;
			jr["Datum Izdavanja Racuna"] = r.DatumIzdavanjaRacuna;
			jr["Ukupan Iznos Racuna"] = r.UkupanIznosRacuna;
			jr["Nacin Placanja"] = r.NacinPlacanja;
			jr["Status Racuna"] = r.Status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Post("/racuni", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			json tijelo = json::parse(req.body);
			int RezervacijaID = tijelo.at("rezervacijaid");
			string Datum = tijelo.at("datum");
			int rezultat=baza.KreirajRacun(RezervacijaID, Datum);
			if (rezultat == -2) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Ne postoji trazena rezervacija\"}", "application/json");
				return;
			}
			if (rezultat == -3) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Trazena rezervacija je otkazana\"}", "application/json");
				return;
			}
			if (rezultat == -4) {
				res.status = 409;
				res.set_content("{\"Greska\":\"Racun vec postoji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri kreiranju racuna\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Racun uspijesno kreiran";
			res.status = 201;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Get("/racuni/neplaceni", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Racun>racuni = baza.UzmiSveNeplaceneRacune("neplacen");
		json rezultat = json::array();
		for (const auto& r : racuni) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Rezervacija ID"] = r.RezervacijaID;
			jr["Datum Izdavanja Racuna"] = r.DatumIzdavanjaRacuna;
			jr["Ukupan Iznos Racuna"] = r.UkupanIznosRacuna;
			jr["Nacin Placanja"] = r.NacinPlacanja;
			jr["Status Racuna"] = r.Status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/racuni/placeni", [&baza](const httplib::Request& req, httplib::Response& res) {
		std::vector<Racun>racuni = baza.UzmiSvePlaceneRacune("placen");
		json rezultat = json::array();
		for (const auto& r : racuni) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Rezervacija ID"] = r.RezervacijaID;
			jr["Datum Izdavanja Racuna"] = r.DatumIzdavanjaRacuna;
			jr["Ukupan Iznos Racuna"] = r.UkupanIznosRacuna;
			jr["Nacin Placanja"] = r.NacinPlacanja;
			jr["Status Racuna"] = r.Status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Get("/moji-racuni", [&baza, &sesije, &sesijeMutex](const httplib::Request& req, httplib::Response& res) {
		auto username = PozivalacIzTokena(req, sesije, sesijeMutex);
		int GostID = baza.UzmiGostID(username);
		if (GostID == -1) {
			res.status = 403;
			res.set_content("{\"Greska\":\"Racun nije povezan sa gostom\"}", "application/json");
			return;
		}
		std::vector<Racun>racuni = baza.UzmiMojeRacune(GostID);
		json rezultat = json::array();
		for (const auto& r : racuni) {
			json jr;
			jr["ID"] = r.ID;
			jr["Ime i Prezime Gosta"] = r.Gost;
			jr["Rezervacija ID"] = r.RezervacijaID;
			jr["Datum Izdavanja Racuna"] = r.DatumIzdavanjaRacuna;
			jr["Ukupan Iznos Racuna"] = r.UkupanIznosRacuna;
			jr["Nacin Placanja"] = r.NacinPlacanja;
			jr["Status Racuna"] = r.Status;
			rezultat.push_back(jr);
		}
		res.set_content(rezultat.dump(4), "application/json");
		});
	server.Put("/racuni/:rezervacijaid/nacinplacanja", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			int RezervacijaID = std::stoi(req.path_params.at("rezervacijaid"));
			json tijelo = json::parse(req.body);
			string NacinPlacanja = tijelo.at("nacinplacanja");
			int rezultat=baza.AzurirajNacinPlacanja(RezervacijaID, NacinPlacanja);
			if (rezultat == -2) {
				res.status = 400;
				res.set_content("{\"Greska\":\"Nevazeci nacin placanja\"}", "application/json");
				return;
			}
			if (rezultat == -3) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Racun za trazenu rezervaciju ne postoji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri azuriranju nacina placanja\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Uspijesno azuriran nacin placanja";
			res.status = 200;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	server.Put("/racuni/:rezervacijaid/statusracuna", [&baza](const httplib::Request& req, httplib::Response& res) {
		try {
			int RezervacijaID = std::stoi(req.path_params.at("rezervacijaid"));
			json tijelo = json::parse(req.body);
			string StatusRacuna = tijelo.at("statusracuna");
			int rezultat=baza.AzurirajStatusRacuna(RezervacijaID, StatusRacuna);
			if (rezultat == -2) {
				res.status = 400;
				res.set_content("{\"Greska\":\"Nevazeci status racuna\"}", "application/json");
				return;
			}
			if (rezultat == -3) {
				res.status = 404;
				res.set_content("{\"Greska\":\"Racun za trazenu rezervaciju ne postoji\"}", "application/json");
				return;
			}
			if (rezultat == -1) {
				res.status = 500;
				res.set_content("{\"Greska\":\"Greska pri azuriranju statusa racuna\"}", "application/json");
				return;
			}
			json Poruka;
			Poruka["Poruka"] = "Uspijesno azuriran status racuna";
			res.status = 200;
			res.set_content(Poruka.dump(4), "application/json");
		}
		catch (const std::exception& e) {
			json Greska;
			Greska["Greska"] = e.what();
			res.status = 400;
			res.set_content(Greska.dump(4), "application/json");
		}
		});
	std::cout << "Server pokrenut na https://localhost:8080" << std::endl;
	server.listen("0.0.0.0", 8080);
	return 0;
}