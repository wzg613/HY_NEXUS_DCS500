package main

import (
	"log"
	"net/http"
	"os"

	"nexus-dcs/server"
)

func main() {
	addr := os.Getenv("NEXUS_HTTP_ADDR")
	if addr == "" {
		addr = ":8086"
	}
	db := os.Getenv("NEXUS_DB")
	if db == "" {
		db = "platform.db"
	}
	st, err := server.Open(db)
	if err != nil {
		log.Fatal(err)
	}
	defer st.Close()
	log.Printf("platform server on %s db=%s", addr, db)
	log.Fatal(http.ListenAndServe(addr, server.NewAPI(st).Handler()))
}
