srd_ecc: srd_ecc.c
	gcc -o srd_ecc srd_ecc.c -lcorrect

clean:
	rm srd_ecc