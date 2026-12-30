#include<iostream>
#include<stdexcept>
#include<string>
#include"Baza.h"
using namespace std;
Baza::Baza(string PutanjaBaze) {
	sqlite3_open(PutanjaBaze.c_str(), &db);
	sqlite3_exec(db, "PRAGMA foreign_keys=ON;", nullptr, nullptr, nullptr);
}
Baza::~Baza() {
	sqlite3_close(db);
}
bool Baza::IzvrsiUpit(string sql,string PORUKAGRESKE) {
	char* errMsg = nullptr;
	int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errMsg);
	if (rc != SQLITE_OK) {
		cout << PORUKAGRESKE << ":" << errMsg << endl;
		sqlite3_free(errMsg);
		return false;
	}
	return true;
}
void Baza::KreirajTabelu() {
	string sqlSoba =
		"CREATE TABLE IF NOT EXISTS Sobe("
		"ID INTEGER PRIMARY KEY AUTOINCREMENT,"
		"BrojSobe INTEGER NOT NULL UNIQUE,"
		"SmjestajniKapacitet INTEGER NOT NULL,"
		"CijenaPoDanu INTEGER NOT NULL,"
		"StatusSobe TEXT NOT NULL DEFAULT 'slobodna' CHECK(StatusSobe IN('slobodna','zauzeta','na odrzavanju')));";
	IzvrsiUpit(sqlSoba, "GRESKA PRI KREIRANJU TABELE SOBE");

	string sqlGost =
		"CREATE TABLE IF NOT EXISTS Gosti("
		"ID INTEGER PRIMARY KEY AUTOINCREMENT,"
		"ImePrezime TEXT NOT NULL,"
		"JMBG TEXT NOT NULL UNIQUE,"
		"Email TEXT NOT NULL);";
	IzvrsiUpit(sqlGost, "GRESKA PRI KREIRANJU TABELE GOSTI");

	string sqlRezervacije =
		"CREATE TABLE IF NOT EXISTS Rezervacije("
		"ID INTEGER PRIMARY KEY AUTOINCREMENT,"
		"GostID INTEGER NOT NULL,"
		"SobaID INTEGER NOT NULL,"
		"Pocetak TEXT NOT NULL,"
		"Kraj TEXT NOT NULL,"
		"StatusRezervacije TEXT NOT NULL DEFAULT 'na cekanju' CHECK(StatusRezervacije IN('na cekanju','u toku','zavrsena','otkazana')),"
		"FOREIGN KEY (GostID) REFERENCES Gosti(ID) ON DELETE RESTRICT,"
		"FOREIGN KEY (SobaID) REFERENCES Sobe(ID) ON DELETE RESTRICT);";
	IzvrsiUpit(sqlRezervacije, "GRESKA PRI KREIRANJU TABELE REZERVACIJE");
	
	string sqlRacun =
		"CREATE TABLE IF NOT EXISTS Racuni("
		"ID INTEGER PRIMARY KEY AUTOINCREMENT,"
		"RezervacijaID INTEGER NOT NULL UNIQUE,"
		"DatumIzdavanjaRacuna TEXT NOT NULL,"
		"UkupanIznosRacuna REAL NOT NULL,"
		"NacinPlacanja TEXT NOT NULL DEFAULT 'gotovina' CHECK(NacinPlacanja IN('gotovina','kartica')),"
		"StatusRacuna TEXT NOT NULL DEFAULT 'neplacen' CHECK(StatusRacuna IN('placen','neplacen')),"
		"FOREIGN KEY (RezervacijaID) REFERENCES Rezervacije(ID) ON DELETE RESTRICT);";
	IzvrsiUpit(sqlRacun, "GRESKA PRI KREIRANJU TABELE RACUNI");

	string sqlKorisnici =
		"CREATE TABLE IF NOT EXISTS Korisnici("
		"ID INTEGER PRIMARY KEY AUTOINCREMENT,"
		"UserName TEXT NOT NULL UNIQUE,"
		"PassWordHash TEXT NOT NULL,"
		"Uloga TEXT NOT NULL DEFAULT 'korisnik',"
		"GostID INTEGER UNIQUE REFERENCES Gosti(ID));";
	IzvrsiUpit(sqlKorisnici, "GRESKA PRI KREIRANJU TABELE KORISNICI");
}
void Baza::KreirajIndex() {
	IzvrsiUpit("CREATE INDEX IF NOT EXISTS idx_rezervacije_gostid ON Rezervacije(GostID);", "GRESKA PRI KREIRANJU INDEXA ZA GOSTA");
	IzvrsiUpit("CREATE INDEX IF NOT EXISTS idx_rezervacije_sobaid ON Rezervacije(SobaID);", "GRESKA PRI KREIRANJU INDEXA ZA SOBE");
}
int Baza::DodajSobu(int BrojSobe, int Kapacitet, int Cijena) {
	sqlite3_stmt* rawStmtProvjera;
	int count = 0;
	string sqlProvjera =
		"SELECT COUNT (*) FROM Sobe WHERE BrojSobe=?;";
	int rc = sqlite3_prepare_v2(db, sqlProvjera.c_str(), -1, &rawStmtProvjera, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE SOBE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtProvjera(rawStmtProvjera);
	sqlite3_bind_text(stmtProvjera.get(), 1, to_string(BrojSobe).c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmtProvjera.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmtProvjera.get(), 0);
	}
	
	if (count > 0) {
		cout << "GRESKA PRI DODAVANJU SOBE-SOBA VEC POSTOJI" << endl;
		return 0;
	}
	sqlite3_stmt* rawStmt;
	string sql =
		"INSERT INTO Sobe(BrojSobe, SmjestajniKapacitet, CijenaPoDanu) VALUES(?, ?, ?);";
	int rc1 = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc1 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI DODAVANJA SOBE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, BrojSobe);
	sqlite3_bind_int(stmt.get(), 2, Kapacitet);
	sqlite3_bind_int(stmt.get(), 3, Cijena);
	rc1 = sqlite3_step(stmt.get());

	if (rc1 != SQLITE_DONE) {
		cout << "GRESKA PRI DODAVANJU SOBE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	cout << "SOBA USPJESNO DODANA" << endl;
	return 1;
}
int Baza::AzurirajStatusSobe(int BrojSobe, string StatusSobe) {
	sqlite3_stmt* rawStmt;
	string sql =
		"UPDATE Sobe SET StatusSobe=? WHERE BrojSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI AZURIRANJA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, StatusSobe.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(stmt.get(), 2, BrojSobe);
	rc = sqlite3_step(stmt.get());
	
	if (rc != SQLITE_DONE) {
		cout << "GRESKA PRI AZURIRANJU STATUSA:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		if (kod == SQLITE_CONSTRAINT_CHECK) {
			return -2;
		}
		return -1;
	}
	if (sqlite3_changes(db) == 0) {
		cout << "GRESKA PRI AZURIRANJU STATUSA:TRAZENA SOBA NE POSTOJI" << endl;
		return 0;
	}
	cout << "STATUS SOBE USPJESNO AZURIRAN" << endl;
	return 1;
}
string Baza::StatusSobe(int BrojSobe) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT StatusSobe "
		"FROM Sobe "
		"WHERE BrojSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA STATUSA SOBE:" << sqlite3_errmsg(db) << endl;
		return "";
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, BrojSobe);
	string status = "";
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		status =(const char*)sqlite3_column_text(stmt.get(), 0);
	}
	
	return status;
}
void Baza::PrikaziSveSobe() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA:" << sqlite3_errmsg(db) << endl;
		return;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		int BrojSobe = sqlite3_column_int(stmt.get(), 1);
		int Kapacitet = sqlite3_column_int(stmt.get(), 2);
		int Cijena = sqlite3_column_int(stmt.get(), 3);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 4);

		cout << "ID:" << ID << endl;
		cout << "Broj Sobe:" << BrojSobe << endl;
		cout << "Kapacitet Sobe/Broj Osoba Koje Soba Moze Primiti:" << Kapacitet << endl;
		cout << "Cijena Po Danu:" << Cijena << " KM" << endl;
		cout << "Status:" << Status << endl;
		cout << "---" << endl;
	}
	
}
int Baza::BrojSoba() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT COUNT (*) FROM Sobe;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI BROJANJA SOBA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	int count = 0;
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt.get(), 0);
	}
	return count;
}
void Baza::PrikaziSveSobePremaStatusu(string Status) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe WHERE StatusSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA:" << sqlite3_errmsg(db) << endl;
		return;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, Status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		int BrojSobe = sqlite3_column_int(stmt.get(), 1);
		int Kapacitet = sqlite3_column_int(stmt.get(), 2);
		int Cijena = sqlite3_column_int(stmt.get(), 3);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 4);

		cout << "ID:" << ID << endl;
		cout << "Broj Sobe:" << BrojSobe << endl;
		cout << "Kapacitet Sobe/Broj Osoba Koje Soba Moze Primiti:" << Kapacitet << endl;
		cout << "Cijena Po Danu:" << Cijena << " KM" << endl;
		cout << "Status:" << Status << endl;
		cout << "---" << endl;
	}
	
}
int Baza::DodajGostaIZakaziRezervaciju(string ImePrezime, string JMBG, string email, int BrojSobe, string Pocetak, string Kraj) {
	std::lock_guard<mutex>lock(mtx);
	if (!IzvrsiUpit("BEGIN TRANSACTION;", "GRESKA PRI POKRETANJU TRANSAKCIJE")) {
		return -1;
	}
	sqlite3_stmt* rawStmtGost;
	string sqlGost =
		"INSERT INTO Gosti(ImePrezime, JMBG, Email) VALUES(?, ?, ?);";
	int rc = sqlite3_prepare_v2(db, sqlGost.c_str(), -1, &rawStmtGost, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI DODAVANJA GOSTA:" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBAC-u");
		return -1;
	}
	StmtPtr stmtGost(rawStmtGost);
	sqlite3_bind_text(stmtGost.get(), 1, ImePrezime.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtGost.get(), 2, JMBG.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtGost.get(), 3, email.c_str(), -1, SQLITE_TRANSIENT);
	rc = sqlite3_step(stmtGost.get());
	if (rc != SQLITE_DONE) {
		cout << "GRESKA PRI DODAVANJU GOSTA:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		if (kod == SQLITE_CONSTRAINT_UNIQUE) {
			return -3;
		}
		return -1;
	}
	int GostID = (int)sqlite3_last_insert_rowid(db);
	sqlite3_stmt* rawStmtProvjeraSobe;
	int SobaID = 0;
	string sqlProvjera =
		"SELECT ID FROM Sobe WHERE BrojSobe=?;";
	int rc1 = sqlite3_prepare_v2(db, sqlProvjera.c_str(), -1, &rawStmtProvjeraSobe, nullptr);
	if (rc1 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE SOBE:" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	StmtPtr stmtProvjeraSobe(rawStmtProvjeraSobe);
	sqlite3_bind_int(stmtProvjeraSobe.get(), 1, BrojSobe);
	if (sqlite3_step(stmtProvjeraSobe.get()) == SQLITE_ROW) {
		SobaID = sqlite3_column_int(stmtProvjeraSobe.get(), 0);
	}
	if (SobaID == 0) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE:TRAZENA SOBA NE POSTOJI" << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -2;
	}
	sqlite3_stmt* rawStmtProvjeraRezervacije;
	int count = 0;
	string sqlProvjeraRezervacije =
		"SELECT COUNT (*) FROM Rezervacije WHERE SobaID=? AND Pocetak<? AND Kraj>? AND StatusRezervacije != 'otkazana';";
	int rc3 = sqlite3_prepare_v2(db, sqlProvjeraRezervacije.c_str(), -1, &rawStmtProvjeraRezervacije, nullptr);
	if (rc3 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	StmtPtr stmtProvjeraRezervacije(rawStmtProvjeraRezervacije);
	sqlite3_bind_int(stmtProvjeraRezervacije.get(), 1, SobaID);
	sqlite3_bind_text(stmtProvjeraRezervacije.get(), 2, Kraj.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtProvjeraRezervacije.get(), 3, Pocetak.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmtProvjeraRezervacije.get())  != SQLITE_ROW) {
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	count = sqlite3_column_int(stmtProvjeraRezervacije.get(), 0);
	if (count > 0) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE-REZERVACIJA ZA TRAZENI VREMENSKI PERIOD VEC POSTOJI" << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return 0;
	}
	sqlite3_stmt* rawStmtRezervacija;
	string sqlRezervacija =
		"INSERT INTO Rezervacije(GostID, SobaID, Pocetak, Kraj) VALUES(?, ?, ?, ?);";
	int rc2 = sqlite3_prepare_v2(db, sqlRezervacija.c_str(), -1, &rawStmtRezervacija, nullptr);
	if (rc2 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI DODAVANJA REZERVACIJE" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	StmtPtr stmtRezervacija(rawStmtRezervacija);
	sqlite3_bind_int(stmtRezervacija.get(), 1, GostID);
	sqlite3_bind_int(stmtRezervacija.get(), 2, SobaID);
	sqlite3_bind_text(stmtRezervacija.get(), 3, Pocetak.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtRezervacija.get(), 4, Kraj.c_str(), -1, SQLITE_TRANSIENT);
	rc2 = sqlite3_step(stmtRezervacija.get());
	if (rc2 != SQLITE_DONE) {
		cout << "GRESKA PRI DODAVANJU REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	if (!IzvrsiUpit("COMMIT;", "GRESKA PRI COMMIT-u")) {
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	int RezervacijaID = sqlite3_last_insert_rowid(db);
	cout << "TRANSAKCIJA USPJESNA-DODANI GOST I REZERVACIJA" << endl;
	return RezervacijaID;
}
int Baza::AzurirajStatusRezervacijeIStatusSobe(int RezervacijaID, int BrojSobe, string NoviStatus) {
	std::lock_guard<mutex>lock(mtx);
	if (!IzvrsiUpit("BEGIN TRANSACTION;", "GRESKA PRI POKRETANJU TRANSAKCIJE")) {
		return -1;
	}
	sqlite3_stmt* rawStmtStatusRerervacije;
	string sqlRezervacija =
		"UPDATE Rezervacije SET StatusRezervacije=? WHERE Rezervacije.ID=?;";
	int rc = sqlite3_prepare_v2(db, sqlRezervacija.c_str(), -1, &rawStmtStatusRerervacije, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI AZURIRANJA STATUSA REZERVACIJE" << sqlite3_errmsg(db) << endl;
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	StmtPtr stmtStatusRerervacije(rawStmtStatusRerervacije);
	sqlite3_bind_text(stmtStatusRerervacije.get(), 1, NoviStatus.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(stmtStatusRerervacije.get(), 2, RezervacijaID);
	rc = sqlite3_step(stmtStatusRerervacije.get());
	
	if (rc != SQLITE_DONE) {
		cout << "GRESKA PRI AZURIRANJU STATUSA REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		if (kod == SQLITE_CONSTRAINT_CHECK) {
			return -2;
		}
		return -1;
	}
	if (sqlite3_changes(db) == 0) {
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -3;
	}
	string trenutniStatusSobe = "";
	if (NoviStatus == "u toku") {
		trenutniStatusSobe = "zauzeta";
	}
	else if (NoviStatus == "otkazana" || NoviStatus == "zavrsena") {
		trenutniStatusSobe = "slobodna";
	}
	if (trenutniStatusSobe != "") {
		sqlite3_stmt* rawStmtStatusSobe;
		string sqlSoba =
			"UPDATE Sobe SET StatusSobe=? WHERE BrojSobe=? AND ID=(SELECT SobaID FROM Rezervacije WHERE ID=?);";
		int rc1 = sqlite3_prepare_v2(db, sqlSoba.c_str(), -1, &rawStmtStatusSobe, nullptr);
		if (rc1 != SQLITE_OK) {
			cout << "GRESKA PRI PRIPREMI AZURIRANJA STATUSA SOBE:" << sqlite3_errmsg(db) << endl;
			IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
			return -1;
		}
		StmtPtr stmtStatusSobe(rawStmtStatusSobe);
		sqlite3_bind_text(stmtStatusSobe.get(), 1, trenutniStatusSobe.c_str(), -1, SQLITE_TRANSIENT);
		sqlite3_bind_int(stmtStatusSobe.get(), 2, BrojSobe);
		sqlite3_bind_int(stmtStatusSobe.get(), 3, RezervacijaID);
		rc1 = sqlite3_step(stmtStatusSobe.get());
		
		if (rc1 != SQLITE_DONE) {
			cout << "GRESKA PRI AZURIRANJU STATUSA SOBE:" << sqlite3_errmsg(db) << endl;
			IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
			return -1;
		}
		if (sqlite3_changes(db) == 0) {
			IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
			return -4;
		}
	}
	if (!IzvrsiUpit("COMMIT;", "GRESKA PRI COMMIT-u")) {
		IzvrsiUpit("ROLLBACK;", "GRESKA PRI ROLLBACK-u");
		return -1;
	}
	cout << "TRANSAKCIJA USPJESNA-AZURIRANI STATUS REZERVACIJE I STATUS SOBE" << endl;
	return 1;
}
string Baza::StatusRezervacijeStatusSobe(int RezervacijaID, int BrojSobe) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Rezervacije.ID=? AND Sobe.BrojSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA STATUSA REZERVACIJE/STATUSA SOBE:" << sqlite3_errmsg(db) << endl;
		return "";
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, RezervacijaID);
	sqlite3_bind_int(stmt.get(), 2, BrojSobe);
	string StatusRezervacije = "";
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		StatusRezervacije = (const char*)sqlite3_column_text(stmt.get(), 0);
	}
	
	return StatusRezervacije;
}
void Baza::PrikaziSveGoste() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Gosti;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA:" << sqlite3_errmsg(db) << endl;
		return;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		string ImePrezime = (const char*)sqlite3_column_text(stmt.get(), 1);
		string JMBG = (const char*)sqlite3_column_text(stmt.get(), 2);
		string email = (const char*)sqlite3_column_text(stmt.get(), 3);
		
        cout << "ID:" << ID << endl;
		cout << "Ime I Prezime Gosta:" << ImePrezime << endl;
		cout << "JMBG:" << JMBG << endl;
		cout << "E-mail Adresa:" << email << endl;
		cout << "---" << endl;
	}
	
}
int Baza::BrojGostiju() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT COUNT (*) FROM Gosti;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI BROJANJA GOSTIJU:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	int count = 0;
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt.get(), 0);
	}
	
	return count;
}
void Baza::PrikaziSveRezervacije() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA:" << sqlite3_errmsg(db) << endl;
		return;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		string ImePrezime = (const char*)sqlite3_column_text(stmt.get(), 1);
		int BrojSobe = sqlite3_column_int(stmt.get(), 2);
		string Pocetak = (const char*)sqlite3_column_text(stmt.get(), 3);
		string Kraj = (const char*)sqlite3_column_text(stmt.get(), 4);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 5);

		cout << "ID:" << ID << endl;
		cout << "Ime I Prezime Gosta:" << ImePrezime << endl;
		cout << "Broj Sobe:" << BrojSobe << endl;
		cout << "Datum Pocetka Rezervacije:" << Pocetak << endl;
		cout << "Datum Kraja Rezervacije:" << Kraj << endl;
		cout << "Status:" << Status << endl;
		cout << "---" << endl;
	}
	
}
int Baza::BrojRezervacija() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT COUNT (*) FROM Rezervacije;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI BROJANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	int count = 0;
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt.get(), 0);
	}
	return count;
}
int Baza::ZakaziRezervacijuPostojecemGostu(string JMBG, int BrojSobe, string Pocetak, string Kraj) {
	std::lock_guard<mutex>lock(mtx);
	sqlite3_stmt* rawStmtProvjeraSobe;
	int SobaID = 0;
	string sqlProvjeraSobe =
		"SELECT ID FROM Sobe WHERE BrojSobe=?;";
	int rc = sqlite3_prepare_v2(db, sqlProvjeraSobe.c_str(), -1, &rawStmtProvjeraSobe, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE SOBE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtProvjeraSobe(rawStmtProvjeraSobe);
	sqlite3_bind_int(stmtProvjeraSobe.get(), 1, BrojSobe);
	if (sqlite3_step(stmtProvjeraSobe.get()) == SQLITE_ROW) {
		SobaID = sqlite3_column_int(stmtProvjeraSobe.get(), 0);
	}
	if (SobaID == 0) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE-NE POSTOJI TRAZENA SOBA" << endl;
		return -2;
	}
	sqlite3_stmt* rawStmtProvjeraRezervacije;
	int count = 0;
	string sqlProvjeraRezervacije =
		"SELECT COUNT (*) FROM Rezervacije WHERE SobaID=? AND Pocetak<? AND Kraj>? AND StatusRezervacije != 'otkazana';";
	int rc1 = sqlite3_prepare_v2(db, sqlProvjeraRezervacije.c_str(), -1, &rawStmtProvjeraRezervacije, nullptr);
	if (rc1 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtProvjeraRezervacije(rawStmtProvjeraRezervacije);
	sqlite3_bind_int(stmtProvjeraRezervacije.get(), 1, SobaID);
	sqlite3_bind_text(stmtProvjeraRezervacije.get(), 2, Kraj.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtProvjeraRezervacije.get(), 3, Pocetak.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmtProvjeraRezervacije.get()) != SQLITE_ROW) {
		return -1;
	}
	count = sqlite3_column_int(stmtProvjeraRezervacije.get(), 0);
	if (count > 0) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE-REZERVACIJA U TRAZENOM VREMENSKOM PERIODU VEC POSTOJI" << endl;
		return -3;
	}
	sqlite3_stmt* rawStmtProvjera;
	int GostID = 0;
	string sqlProvjera =
		"SELECT ID FROM Gosti WHERE JMBG=?;";
	int rc2 = sqlite3_prepare_v2(db, sqlProvjera.c_str(), -1, &rawStmtProvjera, nullptr);
	if (rc2 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE GOSTA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtProvjera(rawStmtProvjera);
	sqlite3_bind_text(stmtProvjera.get(), 1, JMBG.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmtProvjera.get()) == SQLITE_ROW) {
		GostID = sqlite3_column_int(stmtProvjera.get(), 0);
	}
	
	if (GostID == 0) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE-NE POSTOJI TRAZENI GOST" << endl;
		return -4;
	}
	sqlite3_stmt* rawStmt;
	string sql =
		"INSERT INTO Rezervacije(GostID, SobaID, Pocetak, Kraj) VALUES(?, ?, ?, ?);";
	int rc3 = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc3 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI ZAKAZIVANJA REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, GostID);
	sqlite3_bind_int(stmt.get(), 2, SobaID);
	sqlite3_bind_text(stmt.get(), 3, Pocetak.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmt.get(), 4, Kraj.c_str(), -1, SQLITE_TRANSIENT);
	rc3 = sqlite3_step(stmt.get());

	if (rc3 != SQLITE_DONE) {
		cout << "GRESKA PRI ZAKAZIVANJU REZERVACIJE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	int RezervacijaID = (int)sqlite3_last_insert_rowid(db);
	cout << "USPJESNO ZAKAZANA REZERVACIJA POSTOJECEM GOSTU" << endl;
	return RezervacijaID;
}
void Baza::PrikaziSveRezervacijePremaStatusu(string Status) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Rezervacije.StatusRezervacije=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA:" << sqlite3_errmsg(db) << endl;
		return;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, Status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		string Ime = (const char*)sqlite3_column_text(stmt.get(), 0);
		int BrojSobe = sqlite3_column_int(stmt.get(), 1);
		string Pocetak = (const char*)sqlite3_column_text(stmt.get(), 2);
		string Kraj = (const char*)sqlite3_column_text(stmt.get(), 3);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 4);

		cout << "Ime I Prezime Gosta:" << Ime << endl;
		cout << "Broj Sobe:" << BrojSobe << endl;
		cout << "Datum Pocetka Rezervacije:" << Pocetak << endl;
		cout << "Datum Kraja Rezervacije:" << Kraj << endl;
		cout << "Status Rezervacije:" << Status << endl;
		cout << "---" << endl;
	}
	
}
int Baza::KreirajRacun(int RezervacijID, string Datum) {
	std::lock_guard<mutex>lock(mtx);
	sqlite3_stmt* rawStmtProvjera;
	int CijenaPoDanu = 0;
	string Pocetak="", Kraj="";
	string StatusRezervacije = "";
	string sqlProvjera =
		"SELECT Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije, Sobe.CijenaPoDanu "
		"FROM Rezervacije "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Rezervacije.ID=?;";
	int rc = sqlite3_prepare_v2(db, sqlProvjera.c_str(), -1, &rawStmtProvjera, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtProvjera(rawStmtProvjera);
	sqlite3_bind_int(stmtProvjera.get(), 1, RezervacijID);
	if (sqlite3_step(stmtProvjera.get()) == SQLITE_ROW) {
		Pocetak =(const char*) sqlite3_column_text(stmtProvjera.get(), 0);
		Kraj = (const char*)sqlite3_column_text(stmtProvjera.get(), 1);
		StatusRezervacije = (const char*)sqlite3_column_text(stmtProvjera.get(), 2);
		CijenaPoDanu = sqlite3_column_int(stmtProvjera.get(), 3);
	}
	
	if (Pocetak == "" || Kraj == "") {
		cout << "GRESKA PRI KREIRANJU RACUNA-NEPOSTOJI TRAZENA REZERVACIJA" << endl;
		return -2;
	}
	if (StatusRezervacije == "otkazana") {
		cout << "GRESKA PRI KREIRANJU RACUNA-TRAZENA REZERVACIJA JE OTKAZANA" << endl;
		return -3;
	}
	sqlite3_stmt* rawStmtDani;
	double BrojNocenja = 0;
	string sqlDani =
		"SELECT julianday(?) - julianday(?);";
	int rc1 = sqlite3_prepare_v2(db, sqlDani.c_str(), -1, &rawStmtDani, nullptr);
	if (rc1 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE DANA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmtDani(rawStmtDani);
	sqlite3_bind_text(stmtDani.get(), 1, Kraj.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmtDani.get(), 2, Pocetak.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmtDani.get()) != SQLITE_ROW) {
		return -1;
	}
	BrojNocenja = sqlite3_column_double(stmtDani.get(), 0);
	double UkupanIznos = CijenaPoDanu * BrojNocenja;
	sqlite3_stmt* rawStmt;
	string sql =
		"INSERT INTO Racuni(RezervacijaID, DatumIzdavanjaRacuna, UkupanIznosRacuna) VALUES(?, ?, ?);";
	int rc2 = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc2 != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI KREIRANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, RezervacijID);
	sqlite3_bind_text(stmt.get(), 2, Datum.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_double(stmt.get(), 3, UkupanIznos);
	rc2 = sqlite3_step(stmt.get());
	
	if (rc2 != SQLITE_DONE) {
		cout << "GRESKA PRI KREIRANJU RACUNA:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		if (kod == SQLITE_CONSTRAINT_UNIQUE) {
			return -4;
		}
		return -1;
	}
	cout << "RACUN USPJESNO KREIRAN,UKUPAN IZNOS RACUNA-" << UkupanIznos <<" KM"<< endl;
	return 1;
}
int Baza::AzurirajStatusRacuna(int RezervacijaID,string NoviStatus) {
	std::lock_guard<mutex>lock(mtx);
	sqlite3_stmt* rawStmt;
	string sql =
		"UPDATE Racuni SET StatusRacuna=? WHERE RezervacijaID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI AZURIRANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, NoviStatus.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(stmt.get(), 2, RezervacijaID);
	rc = sqlite3_step(stmt.get());
	
	if (rc != SQLITE_DONE) {
		cout << "GRESKA PRI AZURIRANJU RACUNA:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		if (kod == SQLITE_CONSTRAINT_CHECK) {
			return -2;
		}
		return -1;
	}
	if (sqlite3_changes(db) == 0) {
		return -3;
	}
	cout << "USPJESNO AZURIRAN STATUS RACUNA" << endl;
	return 1;
}
string Baza::StatusRacuna(int RezervacijaID) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"WHERE Rezervacije.ID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA STATUSA RACUNA:" << sqlite3_errmsg(db) << endl;
		return "";
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, RezervacijaID);
	string StatusRacuna = "";
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		StatusRacuna = (const char*)sqlite3_column_text(stmt.get(), 0);
	}
	
	return StatusRacuna;
}
int Baza::AzurirajNacinPlacanja(int RezervacijaID, string NoviNacin) {
	std::lock_guard<mutex>lock(mtx);
	sqlite3_stmt* rawStmt;
	string sql =
		"UPDATE Racuni SET NacinPlacanja=? WHERE RezervacijaID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI AZURIRANJA NACINA PLACANJA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, NoviNacin.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(stmt.get(), 2, RezervacijaID);
	rc = sqlite3_step(stmt.get());
	
	if (rc != SQLITE_DONE) {
		cout << "GRESKA PRI AZURIRANJU NACINA PLACANJA:" << sqlite3_errmsg(db) << endl;
		int kod = sqlite3_extended_errcode(db);
		if (kod == SQLITE_CONSTRAINT_CHECK) {
			return -2;
		}
		return -1;
	}
	if (sqlite3_changes(db) == 0) {
		return -3;
	}
	cout << "USPJESNO AZURIRAN NACIN PLACANJA" << endl;
	return 1;
}
string Baza::NacinPlacanja(int RezervacijaID) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.NacinPlacanja "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"WHERE Rezervacije.ID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA NACINA PLACANJA:" << sqlite3_errmsg(db) << endl;
		return "";
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, RezervacijaID);
	string NacinPlacanja = "";
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		NacinPlacanja = (const char*)sqlite3_column_text(stmt.get(), 0);
	}

	return NacinPlacanja;
}
void Baza::PrikaziSveRacune() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA RACUNA:" << sqlite3_errmsg(db) << endl;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		string Ime = (const char*)sqlite3_column_text(stmt.get(), 1);
		int IDRezervacije = sqlite3_column_int(stmt.get(), 2);
		string Datum = (const char*)sqlite3_column_text(stmt.get(), 3);
		double Ukupno = sqlite3_column_double(stmt.get(), 4);
		string Nacin = (const char*)sqlite3_column_text(stmt.get(), 5);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 6);

		cout << "Broj Racuna:" << ID << endl;
		cout << "Ime I Prezime Gosta:" << Ime << endl;
		cout << "Broj Rezervacije:" << IDRezervacije << endl;
		cout << "Datum Izdavanja Racuna:" << Datum << endl;
		cout << "Ukupan Iznos Racuna:" << Ukupno <<" KM"<< endl;
		cout << "Nacin Placanja Racuna:" << Nacin << endl;
		cout << "Status Racuna:" << Status << endl;
		cout << "---" << endl;
	}
	
}
void Baza::PrikaziSveRacunePremaStatusu(string Status) {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Racuni.StatusRacuna=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PRIKAZA RACUNA:" << sqlite3_errmsg(db) << endl;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, Status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		int ID = sqlite3_column_int(stmt.get(), 0);
		string Ime = (const char*)sqlite3_column_text(stmt.get(), 1);
		int IDRezervacije = sqlite3_column_int(stmt.get(), 2);
		string Datum = (const char*)sqlite3_column_text(stmt.get(), 3);
		double Ukupno = sqlite3_column_double(stmt.get(), 4);
		string Nacin = (const char*)sqlite3_column_text(stmt.get(), 5);
		string Status = (const char*)sqlite3_column_text(stmt.get(), 6);

		cout << "Broj Racuna:" << ID << endl;
		cout << "Ime I Prezime Gosta:" << Ime << endl;
		cout << "Broj Rezervacije:" << IDRezervacije << endl;
		cout << "Datum Izdavanja Racuna:" << Datum << endl;
		cout << "Ukupan Iznos Racuna:" << Ukupno << " KM" << endl;
		cout << "Nacin Placanja Racuna:" << Nacin << endl;
		cout << "Status Racuna:" << Status << endl;
		cout << "---" << endl;
	}
	
}
int Baza::BrojRacuna() {
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT COUNT (*) FROM Racuni;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI BROJANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	int count = 0;
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt.get(), 0);
	}
	
	return count;
}
vector<Soba>Baza::UzmiSveSobe() {
	vector<Soba>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA SOBA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Soba s;
		s.ID = sqlite3_column_int(stmt.get(), 0);
		s.BrojSobe = sqlite3_column_int(stmt.get(), 1);
		s.Kapacitet = sqlite3_column_int(stmt.get(), 2);
		s.CijenaPoDanu = sqlite3_column_int(stmt.get(), 3);
		s.Status = (const char*)sqlite3_column_text(stmt.get(), 4);
		rezultat.push_back(s);
	}
	return rezultat;
}
vector<Soba>Baza::UzmiSveSlobodneSobe(string status) {
	vector<Soba>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe WHERE StatusSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA SOBA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Soba s;
		s.ID = sqlite3_column_int(stmt.get(), 0);
		s.BrojSobe = sqlite3_column_int(stmt.get(), 1);
		s.Kapacitet = sqlite3_column_int(stmt.get(), 2);
		s.CijenaPoDanu = sqlite3_column_int(stmt.get(), 3);
		s.Status = (const char*)sqlite3_column_text(stmt.get(), 4);
		rezultat.push_back(s);
	}
	return rezultat;
}
vector<Soba>Baza::UzmiSveZauzeteSobe(string status) {
	vector<Soba>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe WHERE StatusSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA SOBA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Soba s;
		s.ID = sqlite3_column_int(stmt.get(), 0);
		s.BrojSobe = sqlite3_column_int(stmt.get(), 1);
		s.Kapacitet = sqlite3_column_int(stmt.get(), 2);
		s.CijenaPoDanu = sqlite3_column_int(stmt.get(), 3);
		s.Status = (const char*)sqlite3_column_text(stmt.get(), 4);
		rezultat.push_back(s);
	}
	return rezultat;
}
vector<Soba>Baza::UzmiSveSobeNaOdrzavanju(string status) {
	vector<Soba>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Sobe WHERE StatusSobe=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA SOBA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Soba s;
		s.ID = sqlite3_column_int(stmt.get(), 0);
		s.BrojSobe = sqlite3_column_int(stmt.get(), 1);
		s.Kapacitet = sqlite3_column_int(stmt.get(), 2);
		s.CijenaPoDanu = sqlite3_column_int(stmt.get(), 3);
		s.Status = (const char*)sqlite3_column_text(stmt.get(), 4);
		rezultat.push_back(s);
	}
	return rezultat;
}
vector<Gost>Baza::UzmiSveGoste() {
	vector<Gost>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT * FROM Gosti;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA GOSTIJU:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Gost g;
		g.ID = sqlite3_column_int(stmt.get(), 0);
		g.ImePrezime = (const char*)sqlite3_column_text(stmt.get(), 1);
		g.JMBG = (const char*)sqlite3_column_text(stmt.get(), 2);
		g.email = (const char*)sqlite3_column_text(stmt.get(), 3);
		rezultat.push_back(g);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiSveRezervacije() {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiSveRezervacijeNaCekanju(string status) {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRezervacije=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiSveRezervacijeUToku(string status) {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRezervacije=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiSveRezervacijeZavrsena(string status) {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRezervacije=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiSveRezervacijeOtkazana(string status) {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRezervacije=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Rezervacija>Baza::UzmiMojeRezervacije(int GostID) {
	vector<Rezervacija>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Rezervacije.ID, Gosti.ImePrezime, Sobe.BrojSobe, Rezervacije.Pocetak, Rezervacije.Kraj, Rezervacije.StatusRezervacije "
		"FROM Rezervacije "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Rezervacije.GostID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA REZERVACIJA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, GostID);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Rezervacija r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.BrojSobe = sqlite3_column_int(stmt.get(), 2);
		r.datumPocetka = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.datumKraja = (const char*)sqlite3_column_text(stmt.get(), 4);
		r.status = (const char*)sqlite3_column_text(stmt.get(), 5);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Racun>Baza::UzmiSveRacune() {
	vector<Racun>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Racun r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.RezervacijaID = sqlite3_column_int(stmt.get(), 2);
		r.DatumIzdavanjaRacuna = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.UkupanIznosRacuna = sqlite3_column_double(stmt.get(), 4);
		r.NacinPlacanja = (const char*)sqlite3_column_text(stmt.get(), 5);
		r.Status = (const char*)sqlite3_column_text(stmt.get(), 6);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Racun>Baza::UzmiSveNeplaceneRacune(string status) {
	vector<Racun>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRacuna=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Racun r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.RezervacijaID = sqlite3_column_int(stmt.get(), 2);
		r.DatumIzdavanjaRacuna = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.UkupanIznosRacuna = sqlite3_column_double(stmt.get(), 4);
		r.NacinPlacanja = (const char*)sqlite3_column_text(stmt.get(), 5);
		r.Status = (const char*)sqlite3_column_text(stmt.get(), 6);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Racun>Baza::UzmiSvePlaceneRacune(string status) {
	vector<Racun>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE StatusRacuna=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, status.c_str(), -1, SQLITE_TRANSIENT);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Racun r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.RezervacijaID = sqlite3_column_int(stmt.get(), 2);
		r.DatumIzdavanjaRacuna = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.UkupanIznosRacuna = sqlite3_column_double(stmt.get(), 4);
		r.NacinPlacanja = (const char*)sqlite3_column_text(stmt.get(), 5);
		r.Status = (const char*)sqlite3_column_text(stmt.get(), 6);
		rezultat.push_back(r);
	}
	return rezultat;
}
vector<Racun>Baza::UzmiMojeRacune(int GostID) {
	vector<Racun>rezultat;
	sqlite3_stmt* rawStmt;
	string sql =
		"SELECT Racuni.ID, Gosti.ImePrezime, Rezervacije.ID, Racuni.DatumIzdavanjaRacuna, Racuni.UkupanIznosRacuna, Racuni.NacinPlacanja, Racuni.StatusRacuna "
		"FROM Racuni "
		"JOIN Rezervacije ON Racuni.RezervacijaID=Rezervacije.ID "
		"JOIN Gosti ON Rezervacije.GostID=Gosti.ID "
		"JOIN Sobe ON Rezervacije.SobaID=Sobe.ID "
		"WHERE Rezervacije.GostID=?;";
	int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr);
	if (rc != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA RACUNA:" << sqlite3_errmsg(db) << endl;
		return rezultat;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, GostID);
	while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Racun r;
		r.ID = sqlite3_column_int(stmt.get(), 0);
		r.Gost = (const char*)sqlite3_column_text(stmt.get(), 1);
		r.RezervacijaID = sqlite3_column_int(stmt.get(), 2);
		r.DatumIzdavanjaRacuna = (const char*)sqlite3_column_text(stmt.get(), 3);
		r.UkupanIznosRacuna = sqlite3_column_double(stmt.get(), 4);
		r.NacinPlacanja = (const char*)sqlite3_column_text(stmt.get(), 5);
		r.Status = (const char*)sqlite3_column_text(stmt.get(), 6);
		rezultat.push_back(r);
	}
	return rezultat;
}
void Baza::DodajKorisnika(string UserName, string PassWordHash) {
	sqlite3_stmt* rawStmt;
	string sql =
		"INSERT INTO Korisnici(UserName, PassWordHash) VALUES(?, ?);";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		throw std::runtime_error(sqlite3_errmsg(db));
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, UserName.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmt.get(), 2, PassWordHash.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
		throw std::runtime_error(sqlite3_errmsg(db));
	}
	cout << "KORSINIK USPIJESNO DODAN" << endl;
}
string Baza::UzmiHash(string UserName) {
	sqlite3_stmt* rawStmt;
	string PassWord = "";
	string sql =
		"SELECT PassWordHash FROM Korisnici WHERE UserName=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA PASSWORD-a:" << sqlite3_errmsg(db) << endl;
		return PassWord;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, UserName.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		PassWord = (const char*)sqlite3_column_text(stmt.get(), 0);

	}
	return PassWord;
}
bool Baza::PostaviUlogu(string UserName, string Uloga) {
	sqlite3_stmt* rawStmt;
	string sql =
		"UPDATE Korisnici SET Uloga=? WHERE UserName=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI POSTAVLJANJA ULOGE:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, Uloga.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(stmt.get(), 2, UserName.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
		cout << "GRESKA PRI POSTAVLJANJU ULOGE:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	cout << "ULOGA USPIJENSO POSTAVLJENA" << endl;
	return true;
}
string Baza::UzmiUlogu(string UserName) {
	sqlite3_stmt* rawStmt;
	string Uloga = "";
	string sql =
		"SELECT Uloga FROM Korisnici WHERE UserName=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA ULOGE:" << sqlite3_errmsg(db) << endl;
		return Uloga;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, UserName.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Uloga = (const char*)sqlite3_column_text(stmt.get(), 0);
	}
	return Uloga;
}
int Baza::BrojAdmina(string admin) {
	sqlite3_stmt* rawStmt;
	int Broj = 0;
	string sql =
		"SELECT COUNT (*) FROM Korisnici WHERE Uloga=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI BROJANJA ADMIN-a:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, admin.c_str(), -1, nullptr);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		Broj = sqlite3_column_int(stmt.get(), 0);
	}
	return Broj;
}
int Baza::GostPostoji(string jmbg) {
	sqlite3_stmt* rawStmt;
	int GostID = -1;
	string sql =
		"SELECT ID FROM Gosti WHERE JMBG=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE DA LI GOST POSTOJI:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, jmbg.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		GostID = sqlite3_column_int(stmt.get(), 0);
	}
	return GostID;
}
bool Baza::GostImaRacun(int GostID) {
	sqlite3_stmt* rawStmt;
	int count = 0;
	string sql =
		"SELECT COUNT (*) FROM Korisnici WHERE GostID=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI PROVJERE DA LI GOST IMA RACUN:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_int(stmt.get(), 1, GostID);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt.get(), 0);
	}
	if (count > 0) {
		return true;
	}
	return false;
}
bool Baza::PoveziGostaSaRacunom(string jmbg, string username) {
	sqlite3_stmt* rawStmt;
	int GostID = -1;
	string sql =
		"SELECT ID FROM Gosti WHERE JMBG=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA GostID-a:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, jmbg.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		GostID = sqlite3_column_int(stmt.get(), 0);
	}
	if (GostID == -1) {
		return false;
	}
	sqlite3_stmt* rawStmt1;
	string sql1 =
		"UPDATE Korisnici SET GostID=? WHERE UserName=?;";
	if (sqlite3_prepare_v2(db, sql1.c_str(), -1, &rawStmt1, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI POVEZIVANJA RACUNA I GOSTA:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	StmtPtr stmt1(rawStmt1);
	sqlite3_bind_int(stmt1.get(), 1, GostID);
	sqlite3_bind_text(stmt1.get(), 2, username.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt1.get()) != SQLITE_DONE) {
		cout << "GRESKA PRI POVEZIVANJU RACUNA I GOSTA:" << sqlite3_errmsg(db) << endl;
		return false;
	}
	if (sqlite3_changes(db) == 0) {
		return false;
	}
	return true;
}
int Baza::UzmiGostID(string username) {
	sqlite3_stmt* rawStmt;
	int GostID = -1;
	string sql =
		"SELECT GostID FROM Korisnici WHERE UserName=?;";
	if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rawStmt, nullptr) != SQLITE_OK) {
		cout << "GRESKA PRI PRIPREMI UZIMANJA GostID-a:" << sqlite3_errmsg(db) << endl;
		return -1;
	}
	StmtPtr stmt(rawStmt);
	sqlite3_bind_text(stmt.get(), 1, username.c_str(), -1, SQLITE_TRANSIENT);
	if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
		if (sqlite3_column_type(stmt.get(),0) != SQLITE_NULL) {
			GostID = sqlite3_column_int(stmt.get(), 0);
		}
	}
	return GostID;
}