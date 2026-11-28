import React from 'react';
import './styles/header.css';
import { useAnimeStore } from '../src/stores/useAnimeStore';

const Header = () => {

  const toggleModal = useAnimeStore((state) => state.toggleModal)


  return (
    <header className="navContainer">
      <h1>Ani tracker more like weeb wacker</h1>

      <div className="navActions">
        <nav className="navOptions">
          <ul>
            <li><a href="/">Dashboard</a></li>
          </ul>
        </nav>
        <button className="addBtn" onClick={toggleModal}>
          Add
        </button>
      </div>
    </header>
  );
};

export default Header;
