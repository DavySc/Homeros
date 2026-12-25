	CHECK(onin("RVU\n", "Tables") && key('l') == 1 && seen("OWN1"));
	CHECK(onin("RVU\n", "Procedures and") && key('l') == 1 && seen("OWNP"));
	in = "RVU\n";
	P("OWN1\n", 'g', "", "CREATE", 0);
	P("OWN1\n", 's', "UPDATE", "WHERE", 0);
	P("OWN1\n", 's', "DROP", "DROP", 0);
	P("OWN1\n", 'K', "", "Completion time", 0);
	P("OWNP\n", 'g', "", "CREATE", 1);
	P("OWNP\n", 's', "EXECUTE", "BEGIN", 1);
