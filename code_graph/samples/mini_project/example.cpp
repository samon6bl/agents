namespace demo {

struct Base {
  virtual void ping();
  int base_field;
};

struct Derived : Base {
  void ping() override;
  int child;
};

void free_fn();

void caller() {
  Derived d;
  d.ping();
  free_fn();
}

}  // namespace demo
